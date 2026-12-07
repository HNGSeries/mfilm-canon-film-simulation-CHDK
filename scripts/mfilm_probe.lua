--[[
@title M-Film CHDK Probe v0
@chdk_version 1.6
@param t Test ROLL_001.TXT (0=No,1=Yes)
@default t 0
@param f Film (0=portra400,1=gold200,2=hp5)
@default f 0
--]]

-- M-Film CHDK Day-1 Hardware Probe (untested on real camera hardware yet).
-- 1. Detects camera model, firmware sub, CHDK version, propset, battery, disk free space.
-- 2. Measures Free Memory / ARAM / EXMEM in current mode (run once in Play, once in Rec).
-- 3. Evaluates measured RAM against M-Film S (720x480) prototype budgets:
--      Mode A (single-pass 720x480) : >= 2867 KB free
--      Mode B (streaming 720x480)   : >= 1126 KB free  (524 KB working + 400 KB floor + margin)
--      Mode C (fallback 540x360)    : >=  870 KB free  (300 KB working + 400 KB floor + margin)
-- 4. Optionally writes ROLL_001.TXT in the active DCIM folder (Darkrooms-compatible format)
--    without modifying or deleting any .CR2 files.

local FILMS = { [0] = "portra400", [1] = "gold200", [2] = "hp5" }
local LOG_DIR = "A/MFILM"
local LOG_PATH = LOG_DIR .. "/PROBE.LOG"

local function fmt_kb(bytes)
    if not bytes then return "N/A" end
    return string.format("%d KB (%d B)", math.floor(bytes / 1024), bytes)
end

local function read_mem(pool)
    if type(get_meminfo) ~= "function" then
        return nil
    end
    local ok, m = pcall(get_meminfo, pool)
    if not ok or type(m) ~= "table" then
        return nil
    end
    return m
end

local function now_iso()
    local d = os.date("*t")
    if not d then
        return "2026-01-01 00:00:00"
    end
    return string.format("%04d-%02d-%02d %02d:%02d:%02d",
        d.year or 2026, d.month or 1, d.day or 1,
        d.hour or 0, d.min or 0, d.sec or 0)
end

local function ensure_dir(path)
    if type(os.mkdir) == "function" then
        pcall(os.mkdir, path)
    end
end

local function append_log(lines)
    ensure_dir(LOG_DIR)
    local fh = io.open(LOG_PATH, "a")
    if not fh then
        return false, "cannot open " .. LOG_PATH
    end
    for _, line in ipairs(lines) do
        fh:write(line .. "\n")
    end
    fh:write("\n")
    fh:close()
    return true, LOG_PATH
end

local function assess_ram(sys_m, exm_m, comb_m)
    local best_free = 0
    local best_blk = 0
    if comb_m and comb_m.free_size then
        best_free = comb_m.free_size
        best_blk = comb_m.free_block_max_size or 0
    else
        if sys_m and sys_m.free_size then
            best_free = best_free + sys_m.free_size
            if (sys_m.free_block_max_size or 0) > best_blk then
                best_blk = sys_m.free_block_max_size
            end
        end
        if exm_m and exm_m.free_size then
            best_free = best_free + exm_m.free_size
            if (exm_m.free_block_max_size or 0) > best_blk then
                best_blk = exm_m.free_block_max_size
            end
        end
    end

    local free_kb = math.floor(best_free / 1024)
    local blk_kb = math.floor(best_blk / 1024)
    if free_kb >= 2867 and blk_kb >= 140 then
        return "MODE_A_SINGLE_PASS_720x480", free_kb, blk_kb
    elseif free_kb >= 1126 and blk_kb >= 140 then
        return "MODE_B_STREAMING_720x480", free_kb, blk_kb
    elseif free_kb >= 870 and blk_kb >= 110 then
        return "MODE_C_FALLBACK_540x360", free_kb, blk_kb
    else
        return "E-MEM_INSUFFICIENT_FOR_ONCAM_S", free_kb, blk_kb
    end
end

local function format_roll_log(roll_no, film_key, exposures, loaded_ts, frame_name, frame_ts)
    local lines = {
        "# M-Film CHDK roll log",
        string.format("roll = %03d", roll_no),
        "film = " .. film_key,
        string.format("exposures = %d", exposures),
        "loaded = " .. loaded_ts,
        "",
        string.format("1  %s  %s  f/2.8", frame_name, frame_ts),
        "",
        string.format("# rewound %s after 1 of %d frames", frame_ts, exposures),
    }
    return table.concat(lines, "\n") .. "\n"
end

local function test_write_roll_log(film_key)
    local img_dir = "A/DCIM/100CANON"
    if type(get_image_dir) == "function" then
        local ok, d = pcall(get_image_dir)
        if ok and type(d) == "string" and #d > 0 then
            img_dir = d
        end
    end
    local roll_path = img_dir .. "/ROLL_001.TXT"
    local ts = now_iso()
    local frame_name = "IMG_0001.CR2"
    if type(get_exp_count) == "function" then
        local ok, cnt = pcall(get_exp_count)
        if ok and type(cnt) == "number" and cnt > 0 then
            frame_name = string.format("IMG_%04d.CR2", cnt % 10000)
        end
    end

    local content = format_roll_log(1, film_key, 36, ts, frame_name, ts)
    local fh = io.open(roll_path, "wb")
    if not fh then
        return false, "E-LOG: open failed for " .. roll_path
    end
    fh:write(content)
    fh:close()

    -- Read-back verification (must not touch any .CR2 files)
    local rf = io.open(roll_path, "rb")
    if not rf then
        return false, "E-LOG: read-back failed for " .. roll_path
    end
    local got = rf:read("*a")
    rf:close()
    if got ~= content then
        return false, "E-LOG: content mismatch on " .. roll_path
    end
    return true, roll_path .. " (" .. tostring(#got) .. " B)"
end

-- Main execution
local bi = (type(get_buildinfo) == "function") and get_buildinfo() or {}
local is_rec = false
if type(get_mode) == "function" then
    local ok, r = pcall(get_mode)
    if ok then is_rec = r and true or false end
end

local propset = (type(get_propset) == "function") and get_propset() or -1
local vbatt = (type(get_vbatt) == "function") and get_vbatt() or -1
local free_disk_kb = (type(get_free_disk_space) == "function") and get_free_disk_space() or -1

local sys_m = read_mem("system")
local aram_m = read_mem("aram")
local exm_m = read_mem("exmem")
local comb_m = read_mem("combined")
local verdict, free_kb, blk_kb = assess_ram(sys_m, exm_m, comb_m)

local report = {
    "=== M-Film CHDK Probe v0 ===",
    "timestamp   = " .. now_iso(),
    "platform    = " .. tostring(bi.platform or "unknown"),
    "firmware    = " .. tostring(bi.platsub or "unknown"),
    "chdk_ver    = " .. tostring(bi.version or "?") .. " r" .. tostring(bi.build_number or "?"),
    "os          = " .. tostring(bi.os or "unknown"),
    "propset     = " .. tostring(propset),
    "mode        = " .. (is_rec and "REC" or "PLAY"),
    "vbatt_mv    = " .. tostring(vbatt),
    "sd_free_kb  = " .. tostring(free_disk_kb),
    "mem_system  = free " .. fmt_kb(sys_m and sys_m.free_size) .. " | maxblk " .. fmt_kb(sys_m and sys_m.free_block_max_size),
    "mem_aram    = free " .. fmt_kb(aram_m and aram_m.free_size) .. " | maxblk " .. fmt_kb(aram_m and aram_m.free_block_max_size),
    "mem_exmem   = free " .. fmt_kb(exm_m and exm_m.free_size) .. " | maxblk " .. fmt_kb(exm_m and exm_m.free_block_max_size),
    "mem_total   = free " .. tostring(free_kb) .. " KB | maxblk " .. tostring(blk_kb) .. " KB",
    "s_verdict   = " .. verdict,
}

if t == 1 then
    local film_key = FILMS[f] or "portra400"
    local ok, msg = test_write_roll_log(film_key)
    table.insert(report, "roll_test   = " .. (ok and "PASS " or "FAIL ") .. msg)
else
    table.insert(report, "roll_test   = SKIPPED (set t=1 to test ROLL_001.TXT)")
end

for _, line in ipairs(report) do
    print(line)
end

local logged, log_msg = append_log(report)
if logged then
    print("Saved -> " .. log_msg)
else
    print("Log error: " .. log_msg)
end
