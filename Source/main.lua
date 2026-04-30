import "CoreLibs/graphics"
import "CoreLibs/ui"
import "CoreLibs/timer"

local gfx <const> = playdate.graphics
local snd <const> = playdate.sound

local MUSIC_DIR <const> = "music/"
local SCREEN_W <const> = 400
local SCREEN_H <const> = 240
local ROW_H <const> = 28
local SCRUB_SECS_PER_DEG <const> = 10 / 360  -- one full turn = 10 seconds
local END_GUARD <const> = 0.2             -- keep cursor away from end of file

-- albums = { { name, tracks = { { path, title, artist }, ... } }, ... }
local albums = {}
local selectedAlbum = 1
local selectedTrack = 1
local albumScroll = 0
local trackScroll = 0

local player = nil
local playingAlbum = nil
local playingTrack = nil
local loading = false
local cachedLength = 0

local view = "albums" -- "albums" | "tracks" | "playing"

----------------------------------------------------------------------
-- ID3v2 parser (v2.3 + v2.4)
----------------------------------------------------------------------

local function readSynchsafe32(s)
    local b1, b2, b3, b4 = s:byte(1, 4)
    return ((b1 & 0x7F) << 21) | ((b2 & 0x7F) << 14) | ((b3 & 0x7F) << 7) | (b4 & 0x7F)
end

local function readU32BE(s)
    local b1, b2, b3, b4 = s:byte(1, 4)
    return (b1 << 24) | (b2 << 16) | (b3 << 8) | b4
end

local function utf16ToUtf8(bytes, isBE)
    local out = {}
    for i = 1, #bytes - 1, 2 do
        local hi, lo
        if isBE then
            hi, lo = bytes:byte(i), bytes:byte(i + 1)
        else
            hi, lo = bytes:byte(i + 1), bytes:byte(i)
        end
        local cp = (hi << 8) | lo
        if cp == 0 then break end
        if cp < 0x80 then
            out[#out + 1] = string.char(cp)
        elseif cp < 0x800 then
            out[#out + 1] = string.char(0xC0 | (cp >> 6))
            out[#out + 1] = string.char(0x80 | (cp & 0x3F))
        else
            out[#out + 1] = string.char(0xE0 | (cp >> 12))
            out[#out + 1] = string.char(0x80 | ((cp >> 6) & 0x3F))
            out[#out + 1] = string.char(0x80 | (cp & 0x3F))
        end
    end
    return table.concat(out)
end

local function decodeFrame(data)
    if not data or #data < 1 then return "" end
    local enc = data:byte(1)
    local body = data:sub(2)
    if enc == 0 then
        body = body:gsub("\0+$", "")
        return (body:gsub("[\128-\255]", "?"))
    elseif enc == 3 then
        body = body:gsub("\0+$", "")
        return body
    elseif enc == 1 or enc == 2 then
        local isBE = (enc == 2)
        if enc == 1 and #body >= 2 then
            local b1, b2 = body:byte(1, 2)
            if b1 == 0xFF and b2 == 0xFE then
                isBE = false; body = body:sub(3)
            elseif b1 == 0xFE and b2 == 0xFF then
                isBE = true; body = body:sub(3)
            end
        end
        return utf16ToUtf8(body, isBE)
    end
    return ""
end

local function parseID3(path)
    local f = playdate.file.open(path, playdate.file.kFileRead)
    if not f then return nil end
    local header = f:read(10)
    if not header or #header < 10 or header:sub(1, 3) ~= "ID3" then
        f:close(); return nil
    end
    local versionMajor = header:byte(4)
    local size = readSynchsafe32(header:sub(7, 10))
    if size <= 0 or size > 4 * 1024 * 1024 then
        f:close(); return nil
    end
    local body = f:read(size)
    f:close()
    if not body then return nil end

    local tags = {}
    local pos = 1
    while pos + 10 <= #body do
        local frameID = body:sub(pos, pos + 3)
        if not frameID:match("^[A-Z0-9][A-Z0-9][A-Z0-9][A-Z0-9]$") then break end
        local sizeBytes = body:sub(pos + 4, pos + 7)
        local frameSize = (versionMajor == 4) and readSynchsafe32(sizeBytes) or readU32BE(sizeBytes)
        if frameSize <= 0 or pos + 10 + frameSize - 1 > #body then break end
        local frameData = body:sub(pos + 10, pos + 10 + frameSize - 1)
        if frameID == "TIT2" then
            tags.title = decodeFrame(frameData)
        elseif frameID == "TPE1" then
            tags.artist = decodeFrame(frameData)
        elseif frameID == "TALB" then
            tags.album = decodeFrame(frameData)
        end
        pos = pos + 10 + frameSize
    end
    return tags
end

----------------------------------------------------------------------
-- Discovery
----------------------------------------------------------------------

local function basename(path)
    return path:match("([^/]+)$") or path
end

local function stripExt(name)
    return (name:gsub("%.[mM][pP]3$", ""))
end

local function findOrCreateAlbum(name)
    for _, a in ipairs(albums) do
        if a.name == name then return a end
    end
    local a = { name = name, tracks = {} }
    table.insert(albums, a)
    return a
end

local function trim(s)
    return (s:gsub("^%s+", ""):gsub("%s+$", ""))
end

local function buildTrack(path)
    local tags = parseID3(path) or {}
    local title = tags.title and trim(tags.title)
    if not title or title == "" then
        title = stripExt(basename(path))
    end
    return { path = path, title = title, artist = tags.artist and trim(tags.artist) or nil }
end

local function discoverIn(dir, albumName)
    local entries = playdate.file.listFiles(dir) or {}
    for _, f in ipairs(entries) do
        if f:sub(-1) == "/" then
            discoverIn(dir .. f, f:sub(1, -2))
        elseif f:lower():match("%.mp3$") then
            local a = findOrCreateAlbum(albumName)
            table.insert(a.tracks, buildTrack(dir .. f))
        end
    end
end

local function discover()
    discoverIn(MUSIC_DIR, "Singles")
    for i = #albums, 1, -1 do
        if #albums[i].tracks == 0 then table.remove(albums, i) end
    end
    table.sort(albums, function(x, y) return x.name < y.name end)
    for _, a in ipairs(albums) do
        table.sort(a.tracks, function(x, y) return x.path < y.path end)
    end
end

----------------------------------------------------------------------
-- Playback
----------------------------------------------------------------------

local function loadAndPlay(albumIdx, trackIdx)
    if loading then return false end
    loading = true

    local a = albums[albumIdx]
    if not a or #a.tracks == 0 then loading = false; return false end
    trackIdx = ((trackIdx - 1) % #a.tracks) + 1
    local track = a.tracks[trackIdx]

    if player then
        player:setFinishCallback(nil)
        player:stop()
        player = nil
    end

    local p, err = snd.fileplayer.new(track.path)
    if not p then
        print("fileplayer load error for", track.path, ":", err)
        loading = false
        return false
    end

    player = p
    playingAlbum = albumIdx
    playingTrack = trackIdx
    player:setFinishCallback(function()
        playdate.timer.performAfterDelay(0, function()
            loadAndPlay(playingAlbum, playingTrack + 1)
        end)
    end)
    if player:play() == 0 then
        print("fileplayer play() failed for", track.path)
    end
    cachedLength = player:getLength() or 0
    if cachedLength <= 0 then
        playdate.timer.performAfterDelay(250, function()
            if player then cachedLength = player:getLength() or 0 end
        end)
    end
    playdate.setAutoLockDisabled(true)
    loading = false
    return true
end

local function togglePlay()
    if not player then return end
    if player:isPlaying() then
        player:pause()
        playdate.setAutoLockDisabled(false)
    else
        player:play()
        playdate.setAutoLockDisabled(true)
    end
end

-- Crank scrubbing temporarily disabled; revisit after hardware testing.
-- local function scrubByCrank()
--     if not player then return end
--     if playdate.isCrankDocked() then return end
--     if cachedLength <= 0 then return end
--     local change = playdate.getCrankChange()
--     if change == 0 then return end
--     if change > 360 then change = 360 elseif change < -360 then change = -360 end
--     local target = (player:getOffset() or 0) + change * SCRUB_SECS_PER_DEG
--     if target < 0 then target = 0 end
--     if target > cachedLength - END_GUARD then target = math.max(0, cachedLength - END_GUARD) end
--     player:setOffset(target)
-- end

----------------------------------------------------------------------
-- Drawing
----------------------------------------------------------------------

local function formatTime(s)
    s = math.floor(s or 0)
    return string.format("%d:%02d", s // 60, s % 60)
end

local function drawHeader(title)
    gfx.clear()
    gfx.drawText(title, 12, 8)
    gfx.drawLine(0, 32, SCREEN_W, 32)
end

local function drawListRows(items, selectedIdx, scroll, label)
    local visibleRows = math.floor((SCREEN_H - 40) / ROW_H)
    if selectedIdx - scroll >= visibleRows then scroll = selectedIdx - visibleRows + 1 end
    if selectedIdx - scroll < 1 then scroll = selectedIdx - 1 end
    for i = 1, visibleRows do
        local idx = scroll + i
        if items[idx] then
            local y = 40 + (i - 1) * ROW_H
            if idx == selectedIdx then
                gfx.fillRect(0, y - 2, SCREEN_W, ROW_H)
                gfx.setImageDrawMode(gfx.kDrawModeInverted)
            end
            gfx.drawText(label(items[idx]), 12, y)
            gfx.setImageDrawMode(gfx.kDrawModeCopy)
        end
    end
    return scroll
end

local function drawAlbums()
    drawHeader("*Albums*")
    if #albums == 0 then
        gfx.drawTextInRect(
            "No MP3s found.\n\nReboot Playdate to Data Disk\nand copy files to:\n/Data/com.ri604.mp3player/music/",
            20, 60, SCREEN_W - 40, SCREEN_H - 60)
        return
    end
    albumScroll = drawListRows(albums, selectedAlbum, albumScroll, function(a)
        return a.name .. "  (" .. #a.tracks .. ")"
    end)
end

local function drawTracks()
    local a = albums[selectedAlbum]
    drawHeader("*" .. (a and a.name or "Tracks") .. "*")
    if not a then return end
    trackScroll = drawListRows(a.tracks, selectedTrack, trackScroll, function(t)
        return t.title
    end)
end

local function drawPlaying()
    drawHeader("*Now Playing*")
    local a = albums[playingAlbum]
    local track = a and a.tracks[playingTrack]
    if track then
        gfx.drawTextInRect(track.title, 20, 50, SCREEN_W - 40, 30)
        local subtitle = track.artist and (track.artist .. " | " .. (a.name or "")) or (a.name or "")
        gfx.drawTextInRect(subtitle, 20, 86, SCREEN_W - 40, 30)
    end

    local offset = player and player:getOffset() or 0
    local length = cachedLength
    if offset < 0 then offset = 0 end
    if length > 0 and offset > length then offset = length end
    gfx.drawText(formatTime(offset) .. " / " .. formatTime(length), 20, 140)

    local barW = SCREEN_W - 40
    gfx.drawRect(20, 170, barW, 12)
    if length > 0 then
        local fill = math.floor(barW * offset / length)
        if fill < 0 then fill = 0 end
        if fill > barW then fill = barW end
        gfx.fillRect(20, 170, fill, 12)
    end

    gfx.drawText((player and player:isPlaying()) and "A: Pause" or "A: Play", 20, 200)
    gfx.drawText("B: Back", 320, 200)

    -- if playdate.isCrankDocked() then
    --     playdate.ui.crankIndicator:draw()
    -- end
end

----------------------------------------------------------------------
-- Update + input
----------------------------------------------------------------------

-- playdate.ui.crankIndicator:start()

function playdate.update()
    if view == "albums" then
        drawAlbums()
    elseif view == "tracks" then
        drawTracks()
    else
        -- scrubByCrank()
        drawPlaying()
        playdate.timer.updateTimers()
    end
end

function playdate.AButtonDown()
    if view == "albums" then
        if #albums == 0 then return end
        selectedTrack = 1
        trackScroll = 0
        view = "tracks"
    elseif view == "tracks" then
        if loadAndPlay(selectedAlbum, selectedTrack) then
            -- playdate.getCrankChange()  -- drain accumulated change before scrubbing
            view = "playing"
        end
    else
        togglePlay()
    end
end

function playdate.BButtonDown()
    if view == "playing" then
        view = "tracks"
    elseif view == "tracks" then
        view = "albums"
    end
end

local function moveSelection(delta)
    if view == "albums" and #albums > 0 then
        selectedAlbum = ((selectedAlbum - 1 + delta) % #albums) + 1
    elseif view == "tracks" then
        local a = albums[selectedAlbum]
        if a and #a.tracks > 0 then
            selectedTrack = ((selectedTrack - 1 + delta) % #a.tracks) + 1
        end
    end
end

function playdate.upButtonDown() moveSelection(-1) end
function playdate.downButtonDown() moveSelection(1) end

function playdate.rightButtonDown()
    if view == "playing" and playingAlbum then
        loadAndPlay(playingAlbum, playingTrack + 1)
    end
end

function playdate.leftButtonDown()
    if view == "playing" and playingAlbum then
        loadAndPlay(playingAlbum, playingTrack - 1)
    end
end

gfx.setFont(gfx.getSystemFont(gfx.font.kVariantBold))

discover()
