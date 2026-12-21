-- SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
-- SPDX-License-Identifier: Apache-2.0
--
-- Wireshark dissector for the E3 interface (E3AP) of libe3.
--
-- The dissector holds no per-message code. It interprets the tables in schema/, which
-- gen_schema.py generates from the grammar files, so a grammar change is a regeneration.
--
--   transports  ZMQ over TCP (ZMTP 3.x), POSIX over TCP (4-octet length prefix),
--               SCTP (PPID 0x00E3A001)
--   encodings   APER, JSON, Protobuf (set in Preferences; JSON is also detected)
--   payloads    service-model contents, when a RAN function identifier is mapped to a
--               service model in Preferences
--
-- Install: copy this file and the schema/ folder into a Wireshark plugin directory.
-- See README.md.

local E3AP_PPID = 0x00E3A001

-- ------------------------------------------------------------------------ locate schemas

local script_dir = (debug.getinfo(1, "S").source:match("^@(.*[/\\])")) or "./"

local function load_schema(file)
  local ok, res = pcall(dofile, script_dir .. "schema/" .. file)
  if not ok then
    print("e3ap: cannot load schema/" .. file .. ": " .. tostring(res))
    return nil
  end
  return res
end

local aper_schema = load_schema("e3ap_aper.lua")
local pb_schema = load_schema("e3ap_pb.lua")

local sms = {} -- name -> table with .aper, .pb, .carriers, .carriers_pb
do
  local ok, dir = pcall(Dir.open, script_dir .. "schema", ".lua")
  if ok and dir then
    for f in dir do
      local name = f:match("^sm_(.+)%.lua$")
      if name then
        local s = load_schema(f)
        if s then sms[s.name or name] = s end
      end
    end
  end
end

-- ------------------------------------------------------------------------ protocol and fields

local e3ap = Proto("e3ap", "E3 Application Protocol")

local ef_malformed = ProtoExpert.new("e3ap.malformed", "E3AP malformed",
  expert.group.MALFORMED, expert.severity.ERROR)
local ef_sm = ProtoExpert.new("e3ap.sm_undecoded", "E3AP service-model payload not decoded",
  expert.group.UNDECODED, expert.severity.NOTE)
e3ap.experts = { ef_malformed, ef_sm }

local f_type = ProtoField.string("e3ap.type", "Message type")
local f_time = ProtoField.absolute_time("e3ap.time", "Timestamp (time)", base.UTC)
local f_len = ProtoField.uint32("e3ap.length", "Length prefix", base.DEC)
local f_stream = ProtoField.uint16("e3ap.sctp_stream", "SCTP stream", base.DEC)
local f_zframe = ProtoField.string("e3ap.zmtp", "ZMTP")
local f_zmore = ProtoField.bool("e3ap.zmtp.more", "More", 8, nil, 0x01)

local fields = {} -- key -> ProtoField
local ftypes = {} -- key -> field type name

local function fkey(prefix, path)
  if prefix == "" then return path end
  if path == "" then return prefix end
  return prefix .. "." .. path
end
local field_list = { f_type, f_time, f_len, f_stream, f_zframe, f_zmore }

local function reg(prefix, path, ftype, label, extra)
  local key = fkey(prefix, path)
  if key == "" or fields[key] then return end
  local abbr = "e3ap." .. key
  local name = label or path:match("([^.]+)$") or key
  local f
  if ftype == "none" then f = ProtoField.none(abbr, name)
  elseif ftype == "u32" then f = ProtoField.uint32(abbr, name, base.DEC)
  elseif ftype == "u64" then f = ProtoField.uint64(abbr, name, base.DEC)
  elseif ftype == "i32" then f = ProtoField.int32(abbr, name, base.DEC)
  elseif ftype == "i64" then f = ProtoField.int64(abbr, name, base.DEC)
  elseif ftype == "f32" then f = ProtoField.float(abbr, name)
  elseif ftype == "f64" then f = ProtoField.double(abbr, name)
  elseif ftype == "bool" then f = ProtoField.bool(abbr, name)
  elseif ftype == "str" then f = ProtoField.string(abbr, name)
  elseif ftype == "bytes" then f = ProtoField.bytes(abbr, name)
  elseif ftype == "enum" then f = ProtoField.uint32(abbr, name, base.DEC, extra)
  else error("unknown field type " .. tostring(ftype)) end
  fields[key] = f
  ftypes[key] = ftype
  field_list[#field_list + 1] = f
end

local function join(path, n)
  if path == "" then return n end
  return path .. "." .. n
end

-- ------------------------------------------------------------------------ APER: schema walk

local TEXT_REFS = { ["E3-Name"] = true, ["E3-Version"] = true, ["E3-Text"] = true }

local function resolve(types, node)
  local rn
  local guard = 0
  while node.k == "ref" do
    rn = rn or node.n
    node = types[node.n]
    guard = guard + 1
    if not node or guard > 16 then error("bad reference") end
  end
  return node, rn
end

local function int_ftype(node)
  if node.lo and node.lo >= 0 then
    if node.hi and node.hi <= 0xFFFFFFFF then return "u32" end
    return "u64"
  end
  return "i64"
end

local function enum_values(node)
  local vs = {}
  for i, n in ipairs(node.root) do vs[node.val[i]] = n end
  if node.add then for i, n in ipairs(node.add) do vs[node.addval[i]] = n end end
  return vs
end

local function walk_aper(prefix, types, node, path, depth)
  if depth > 24 then error("schema too deep at " .. path) end
  local rn
  node, rn = resolve(types, node)
  local k = node.k
  if k == "seq" then
    reg(prefix, path, "none")
    for _, m in ipairs(node.root) do walk_aper(prefix, types, m.t, join(path, m.n), depth + 1) end
    for _, m in ipairs(node.add or {}) do walk_aper(prefix, types, m.t, join(path, m.n), depth + 1) end
  elseif k == "choice" then
    reg(prefix, path, "none")
    for _, a in ipairs(node.root) do walk_aper(prefix, types, a.t, join(path, a.n), depth + 1) end
    for _, a in ipairs(node.add or {}) do walk_aper(prefix, types, a.t, join(path, a.n), depth + 1) end
  elseif k == "seqof" then
    reg(prefix, path, "none")
    walk_aper(prefix, types, node.t, path .. ".item", depth + 1)
  elseif k == "int" then reg(prefix, path, int_ftype(node))
  elseif k == "oct" then reg(prefix, path, (rn and TEXT_REFS[rn]) and "str" or "bytes")
  elseif k == "bits" then reg(prefix, path, "bytes")
  elseif k == "bool" then reg(prefix, path, "bool")
  elseif k == "enum" then reg(prefix, path, "enum", nil, enum_values(node))
  else error("unknown kind " .. tostring(k)) end
end

if aper_schema then
  walk_aper("", aper_schema.types, aper_schema.types[aper_schema.root], "", 0)
end

for name, sm in pairs(sms) do
  if sm.aper and sm.carriers then
    for carrier, tname in pairs(sm.carriers) do
      local ok, err = pcall(walk_aper, "sm." .. name .. "." .. carrier, sm.aper.types,
        { k = "ref", n = tname }, "", 0)
      if not ok then print("e3ap: sm " .. name .. ": " .. tostring(err)) end
    end
  end
end

-- ------------------------------------------------------------------------ Protobuf: schema walk

local PB_FTYPE = {
  uint32 = "u32", fixed32 = "u32", uint64 = "u64", fixed64 = "u64",
  int32 = "i32", sint32 = "i32", sfixed32 = "i32", int64 = "i64", sint64 = "i64", sfixed64 = "i64",
  bool = "bool", string = "str", bytes = "bytes", float = "f32", double = "f64",
}

local function walk_pb(prefix, schema, mname, path, depth)
  if depth > 24 then error("schema too deep at " .. path) end
  reg(prefix, path, "none")
  for _, f in pairs(schema.msgs[mname]) do
    local p = join(path, f.n)
    if f.t == "msg" then walk_pb(prefix, schema, f.m, p, depth + 1)
    elseif f.t == "enum" then reg(prefix, p, "enum", nil, schema.enums[f.m])
    else reg(prefix, p, PB_FTYPE[f.t]) end
  end
end

if pb_schema then walk_pb("pb", pb_schema, pb_schema.root, "", 0) end
for name, sm in pairs(sms) do
  if sm.pb and sm.carriers_pb then
    for carrier, mname in pairs(sm.carriers_pb) do
      local ok, err = pcall(walk_pb, "pb.sm." .. name .. "." .. carrier, sm.pb, mname, "", 0)
      if not ok then print("e3ap: sm " .. name .. " (protobuf): " .. tostring(err)) end
    end
  end
end

e3ap.fields = field_list

-- ------------------------------------------------------------------------ preferences

local ENCODINGS = { { 1, "APER", 1 }, { 2, "JSON", 2 }, { 3, "Protobuf", 3 } }
local LINKS = { { 1, "Auto-detect", 1 }, { 2, "ZMQ (ZMTP over TCP)", 2 }, { 3, "POSIX (length-prefixed TCP)", 3 } }

e3ap.prefs.encoding = Pref.enum("Encoding", 1,
  "How the PDUs are encoded. JSON is also detected from the text. APER and Protobuf cannot be "
  .. "told apart on the wire.", ENCODINGS, false)
e3ap.prefs.link = Pref.enum("TCP link", 1,
  "How TCP carries the PDUs. Auto-detect looks for the ZMTP greeting at the start of a "
  .. "connection.", LINKS, false)
e3ap.prefs.ports = Pref.range("TCP ports", "9990,9991,9999",
  "TCP ports that carry E3. 9990 is the setup port (ZMQ and POSIX), 9999 dApp to RAN and 9991 "
  .. "RAN to dApp (ZMQ).", 65535)
e3ap.prefs.sm_map = Pref.string("RAN function to service model", "",
  "Comma-separated identifier=name pairs, for example 1=spectrum,2=l1_kpm. Known names: "
  .. (function()
    local names = {}
    for n in pairs(sms) do names[#names + 1] = n end
    table.sort(names)
    return #names > 0 and table.concat(names, ", ") or "none loaded"
  end)())
e3ap.prefs.sm_default = Pref.string("Default service model", "",
  "Used for a payload whose RAN function identifier is not in the table above.")

local tcp_table = DissectorTable.get("tcp.port")
local registered_ports = ""
local sm_by_fn = {}

local function range_ports(spec)
  local out = {}
  for part in spec:gmatch("[^,%s]+") do
    local a, b = part:match("^(%d+)%-(%d+)$")
    if a then for p = tonumber(a), tonumber(b) do out[#out + 1] = p end
    elseif tonumber(part) then out[#out + 1] = tonumber(part) end
  end
  return out
end

local function apply_prefs()
  local spec = tostring(e3ap.prefs.ports)
  if spec ~= registered_ports then
    for _, p in ipairs(range_ports(registered_ports)) do tcp_table:remove(p, e3ap) end
    for _, p in ipairs(range_ports(spec)) do tcp_table:add(p, e3ap) end
    registered_ports = spec
  end
  sm_by_fn = {}
  for id, name in tostring(e3ap.prefs.sm_map):gmatch("(%d+)%s*=%s*([%w_%-]+)") do
    sm_by_fn[tonumber(id)] = name
  end
end

-- Wireshark does not always call prefs_changed at startup, so apply the defaults here.
e3ap.prefs_changed = apply_prefs

-- ------------------------------------------------------------------------ APER decoder

local Reader = {}
Reader.__index = Reader

local function reader(s, startbit, endbit)
  return setmetatable({ s = s, p = startbit, e = endbit or #s * 8 }, Reader)
end

function Reader:bits(n)
  if n == 0 then return 0 end
  if self.p + n > self.e then error("truncated PDU") end
  local v, p = 0, self.p
  while n > 0 do
    local byte = self.s:byte((p >> 3) + 1)
    local off = p & 7
    local take = math.min(8 - off, n)
    v = (v << take) | ((byte >> (8 - off - take)) & ((1 << take) - 1))
    p = p + take
    n = n - take
  end
  self.p = p
  return v
end

function Reader:align() self.p = (self.p + 7) & ~7 end

function Reader:octets(n)
  self:align()
  if self.p + n * 8 > self.e then error("truncated PDU") end
  local st = self.p >> 3
  self.p = self.p + n * 8
  return self.s:sub(st + 1, st + n), st
end

local function ceil_log2(n) -- bits that hold 0..n-1
  local b, v = 0, n - 1
  while v > 0 do b = b + 1; v = v >> 1 end
  return b
end

local function octets_for(range) -- octets that hold 0..range-1
  local n, v = 1, range - 1
  while v > 0xFF do n = n + 1; v = v >> 8 end
  return n
end

-- X.691 10.5: constrained whole number, ALIGNED variant
local function constrained(r, lo, hi)
  local range = hi - lo + 1
  if range == 1 then return lo end
  if range <= 255 then return lo + r:bits(ceil_log2(range)) end
  if range == 256 then r:align(); return lo + r:bits(8) end
  if range <= 65536 then r:align(); return lo + r:bits(16) end
  local maxo = octets_for(range)
  local lb = ceil_log2(maxo)
  local n = (lb > 0 and r:bits(lb) or 0) + 1
  r:align()
  return lo + r:bits(8 * n)
end

-- X.691 11.9: unconstrained length determinant. Returns length, fragmented-flag.
local function length_det(r)
  r:align()
  local b = r:bits(8)
  if b < 0x80 then return b, false end
  if b < 0xC0 then return ((b & 0x3F) << 8) | r:bits(8), false end
  return (b & 0x3F) * 16384, true
end

local function small_number(r) -- normally small non-negative whole number
  if r:bits(1) == 0 then return r:bits(6) end
  local n = length_det(r)
  return r:bits(8 * n)
end

local function sized_length(r, lo, hi)
  lo = lo or 0
  if hi and hi < 65536 then
    if lo == hi then return lo, false end
    return constrained(r, lo, hi), false
  end
  return length_det(r)
end

local function mk(n, path, k, v, off, len, rn)
  return { n = n, path = path, k = k, v = v, off = off, len = len, rn = rn }
end

local decode_aper

local function span(r, p0, n, path, k, v, rn)
  local off = p0 >> 3
  local len = ((r.p + 7) >> 3) - off
  if len < 0 then len = 0 end
  if len == 0 and r.p > p0 then len = 1 end
  return mk(n, path, k, v, off, len, rn)
end

local function dec_open_type(r, types, node, path, name)
  local n = length_det(r)
  r:align()
  local start = r.p
  if start + n * 8 > r.e then error("truncated extension addition") end
  local out
  if node then
    local sub = reader(r.s, start, start + n * 8)
    local ok, res = pcall(decode_aper, sub, types, node, path, name)
    if ok then out = res end
  end
  r.p = start + n * 8
  return out, n
end

decode_aper = function(r, types, node, path, name)
  local rn
  node, rn = resolve(types, node)
  local p0 = r.p
  local k = node.k
  if k == "seq" then
    local ext = false
    if node.ext then ext = r:bits(1) == 1 end
    local present = {}
    for i, m in ipairs(node.root) do
      if m.opt then present[i] = r:bits(1) == 1 end
    end
    local out = mk(name, path, "seq", nil, p0 >> 3, 0, rn)
    out.ch = {}
    for i, m in ipairs(node.root) do
      if not m.opt or present[i] then
        out.ch[#out.ch + 1] = decode_aper(r, types, m.t, join(path, m.n), m.n)
      end
    end
    if ext then
      local n = small_number(r)
      n = n + 1
      local map = {}
      for i = 1, n do map[i] = r:bits(1) == 1 end
      for i = 1, n do
        if map[i] then
          local m = node.add and node.add[i]
          local sub = dec_open_type(r, types, m and m.t, m and join(path, m.n), m and m.n)
          if sub then out.ch[#out.ch + 1] = sub
          else out.unknown_ext = (out.unknown_ext or 0) + 1 end
        end
      end
    end
    out.len = ((r.p + 7) >> 3) - out.off
    return out
  elseif k == "choice" then
    local ext = false
    if node.ext then ext = r:bits(1) == 1 end
    local out = mk(name, path, "choice", nil, p0 >> 3, 0, rn)
    if not ext then
      local idx = constrained(r, 0, #node.root - 1)
      local alt = node.root[idx + 1]
      if not alt then error("bad choice index " .. idx) end
      out.alt = alt.n
      out.ch = { decode_aper(r, types, alt.t, join(path, alt.n), alt.n) }
    else
      local idx = small_number(r)
      local alt = node.add and node.add[idx + 1]
      local sub = dec_open_type(r, types, alt and alt.t, alt and join(path, alt.n), alt and alt.n)
      out.alt = alt and alt.n or ("extension " .. idx)
      out.ch = sub and { sub } or {}
    end
    out.len = ((r.p + 7) >> 3) - out.off
    return out
  elseif k == "seqof" then
    local count = sized_length(r, node.lo, node.hi)
    local out = mk(name, path, "list", count, p0 >> 3, 0, rn)
    out.ch = {}
    for i = 1, count do
      out.ch[i] = decode_aper(r, types, node.t, path .. ".item", name .. "[" .. (i - 1) .. "]")
    end
    out.len = ((r.p + 7) >> 3) - out.off
    return out
  elseif k == "int" then
    local v
    if node.lo and node.hi then
      v = constrained(r, node.lo, node.hi)
    elseif node.lo then
      local n = length_det(r)
      v = node.lo + r:bits(8 * n)
    else
      local n = length_det(r)
      if n > 8 then error("integer wider than 64 bits") end
      v = n > 0 and r:bits(8 * n) or 0
      if n > 0 and n < 8 and (v >> (8 * n - 1)) & 1 == 1 then v = v - (1 << (8 * n)) end
    end
    return span(r, p0, name, path, "int", v, rn)
  elseif k == "bool" then
    return span(r, p0, name, path, "bool", r:bits(1) == 1, rn)
  elseif k == "enum" then
    local nroot = #node.root
    local ext = false
    if node.ext then ext = r:bits(1) == 1 end
    local v, label
    if not ext then
      local idx = constrained(r, 0, nroot - 1)
      v, label = node.val[idx + 1], node.root[idx + 1]
    else
      local idx = small_number(r)
      v, label = node.addval and node.addval[idx + 1], node.add and node.add[idx + 1]
    end
    if v == nil then error("bad enumerated index") end
    local out = span(r, p0, name, path, "enum", v, rn)
    out.label = label
    return out
  elseif k == "oct" then
    local lo, hi = node.lo, node.hi
    local s, st
    local fragmented = false
    if lo and hi and lo == hi then
      if lo == 0 then s, st = "", p0 >> 3
      elseif lo <= 2 then
        local v = r:bits(lo * 8)
        s = string.pack(">I" .. lo, v); st = p0 >> 3
      else s, st = r:octets(lo) end
    else
      local n, frag = sized_length(r, lo, hi)
      if frag then
        fragmented = true
        local parts = {}
        local first
        while true do
          local chunk, at = r:octets(n)
          first = first or at
          parts[#parts + 1] = chunk
          local m, more = length_det(r)
          n = m
          if not more then
            local last = r:octets(n)
            parts[#parts + 1] = last
            break
          end
        end
        s, st = table.concat(parts), first
      elseif n == 0 then s, st = "", r.p >> 3
      else s, st = r:octets(n) end
    end
    local out = mk(name, path, "oct", s, st, #s, rn)
    out.frag = fragmented
    return out
  elseif k == "bits" then
    -- X.691 16: a fixed size of up to 16 bits is not aligned; any other size is aligned, after
    -- its length when the size is not fixed. Shown as octets, first bit in the high bit.
    local lo, hi = node.lo or 0, node.hi
    local n
    if hi and lo == hi then
      n = lo
      if n > 16 then r:align() end
    else
      local frag
      n, frag = sized_length(r, lo, hi)
      if frag then error("fragmented BIT STRING") end
      if n > 0 then r:align() end
    end
    local st = r.p >> 3
    local parts = {}
    local left = n
    while left > 0 do
      local take = math.min(8, left)
      parts[#parts + 1] = string.char((r:bits(take) << (8 - take)) & 0xFF)
      left = left - take
    end
    local s = table.concat(parts)
    local out = mk(name, path, "oct", s, st, #s, rn)
    out.nbits = n
    return out
  end
  error("unsupported schema kind " .. tostring(k))
end

-- ------------------------------------------------------------------------ Protobuf decoder

local function varint(s, pos, e)
  local v, shift = 0, 0
  while true do
    if pos > e then error("truncated varint") end
    local b = s:byte(pos)
    pos = pos + 1
    v = v | ((b & 0x7F) << shift)
    if b < 0x80 then return v, pos end
    shift = shift + 7
    if shift > 63 then error("varint too long") end
  end
end

local PB_VARINT = { uint32 = true, uint64 = true, int32 = true, int64 = true, sint32 = true,
  sint64 = true, bool = true, enum = true }
local PB_FIX32 = { fixed32 = true, sfixed32 = true, float = true }
local PB_FIX64 = { fixed64 = true, sfixed64 = true, double = true }

local function pb_value(f, raw)
  local t = f.t
  if t == "sint32" or t == "sint64" then return (raw >> 1) ~ -(raw & 1) end
  if t == "int32" then return ((raw & 0xFFFFFFFF) ~ 0x80000000) - 0x80000000 end
  if t == "bool" then return raw ~= 0 end
  if t == "uint32" or t == "fixed32" then return raw & 0xFFFFFFFF end
  return raw
end

local function decode_pb(schema, mname, s, pos, e, path, depth)
  if depth > 24 then error("protobuf nested too deep") end
  local out = { n = mname, path = path, k = "msg", off = pos - 1, ch = {} }
  local msgf = schema.msgs[mname]
  while pos <= e do
    local start = pos
    local tag
    tag, pos = varint(s, pos, e)
    local num, wt = tag >> 3, tag & 7
    local f = msgf[num]
    local raw, len
    if wt == 0 then raw, pos = varint(s, pos, e)
    elseif wt == 1 then
      if pos + 7 > e then error("truncated fixed64") end
      raw = s:sub(pos, pos + 7); pos = pos + 8
    elseif wt == 5 then
      if pos + 3 > e then error("truncated fixed32") end
      raw = s:sub(pos, pos + 3); pos = pos + 4
    elseif wt == 2 then
      len, pos = varint(s, pos, e)
      if pos + len - 1 > e then error("truncated length-delimited field") end
      raw = s:sub(pos, pos + len - 1)
    else error("unsupported wire type " .. wt) end
    local dataoff = (wt == 2) and (pos - 1) or (start - 1)
    local datalen = (wt == 2) and len or (pos - start)
    if wt == 2 then pos = pos + len end
    if not f then
      out.ch[#out.ch + 1] = { n = "field " .. num, path = nil, k = "unknown", v = wt, off = start - 1,
        len = pos - start }
    else
      local p = join(path, f.n)
      local t = f.t
      if t == "msg" then
        local sub = decode_pb(schema, f.m, s, dataoff + 1, dataoff + datalen, p, depth + 1)
        sub.n, sub.off, sub.len = f.n, dataoff, datalen
        out.ch[#out.ch + 1] = sub
      elseif t == "string" or t == "bytes" then
        out.ch[#out.ch + 1] = { n = f.n, path = p, k = "oct", v = raw, off = dataoff, len = datalen,
          rn = (t == "string") and "E3-Text" or nil }
      elseif wt == 2 and (PB_VARINT[t] or PB_FIX32[t] or PB_FIX64[t]) then -- packed
        local q, qe = 1, #raw
        while q <= qe do
          local v
          if PB_VARINT[t] then v, q = varint(raw, q, qe)
          elseif PB_FIX32[t] then v = raw:sub(q, q + 3); q = q + 4
          else v = raw:sub(q, q + 7); q = q + 8 end
          out.ch[#out.ch + 1] = { n = f.n, path = p, k = (t == "enum") and "enum" or "int",
            v = PB_VARINT[t] and pb_value(f, v) or v, off = dataoff, len = datalen, packed = true,
            ft = t, m = f.m }
        end
      else
        local v
        if wt == 0 then v = pb_value(f, raw)
        elseif wt == 5 then
          v = (t == "float") and string.unpack("<f", raw) or string.unpack("<I4", raw)
          if t == "sfixed32" then v = ((v ~ 0x80000000) - 0x80000000) end
        else
          v = (t == "double") and string.unpack("<d", raw) or string.unpack("<i8", raw)
        end
        out.ch[#out.ch + 1] = { n = f.n, path = p, k = (t == "bool") and "bool" or (t == "enum") and "enum" or "int",
          v = v, off = dataoff, len = datalen, ft = t, m = f.m }
      end
    end
  end
  out.len = e - out.off
  return out
end

-- ------------------------------------------------------------------------ rendering

local function safe_range(tvb, off, len)
  local total = tvb:len()
  if off > total then off = total end
  if off + len > total then len = total - off end
  if len < 0 then len = 0 end
  return tvb(off, len)
end

local function printable(s)
  return #s > 0 and #s <= 256 and not s:find("[^\32-\126]")
end

local function hex_preview(s)
  local n = math.min(#s, 16)
  return (s:sub(1, n):gsub(".", function(c) return string.format("%02x", c:byte()) end))
    .. (#s > n and "..." or "")
end

local function norm(n) return (n or ""):gsub("_", ""):lower() end

-- E3AP fields that carry service-model payloads, by normalized name (Protobuf spells them
-- ran_function_data, ...) -> the name the SM manifests use
local CARRIER = { ranfunctiondata = "ranFunctionData", protocoldata = "protocolData",
  actiondata = "actionData", reportdata = "reportData", xappcontroldata = "xAppControlData",
  controloutcome = "controlOutcome" }

local function find_sm(ranfn)
  local name = sm_by_fn[ranfn or -1]
  if not name or name == "" then
    name = tostring(e3ap.prefs.sm_default)
    if name == "" then return nil end
  end
  return sms[name], name
end

local render, render_sm

local function render_children(tree, tvb, pinfo, node, ctx)
  -- the RAN function identifier of this level selects the service model for its payloads
  local c = ctx
  for _, ch in ipairs(node.ch or {}) do
    if norm(ch.n) == "ranfunctionidentifier" and type(ch.v) == "number" then
      c = { ranfn = ch.v, prefix = ctx.prefix, enc = ctx.enc, inner = ctx.inner }
      break
    end
  end
  for _, ch in ipairs(node.ch or {}) do render(tree, tvb, pinfo, ch, c) end
end

local function expert_note(item, pinfo, ef, text)
  item:add_proto_expert_info(ef, text)
end

render_sm = function(item, tvb, pinfo, node, ctx)
  local sm, smname = find_sm(ctx.ranfn)
  if not sm then return end
  local payload = node.v
  local carrier = CARRIER[norm(node.n)]
  if not carrier then return end
  local ptvb = node.rt or tvb(node.off, node.len):tvb()
  local function fail(res)
    item:add_proto_expert_info(ef_sm, "Service model " .. smname .. " payload did not decode: " .. tostring(res))
  end
  if ctx.enc == "aper" and sm.aper and sm.carriers and sm.carriers[carrier] then
    local tname = sm.carriers[carrier]
    local ok, res = pcall(decode_aper, reader(payload, 0), sm.aper.types, { k = "ref", n = tname }, "", tname)
    if ok then
      local sub = item:add(e3ap, ptvb(), "Service model " .. smname .. ": " .. tname)
      local c = { ranfn = ctx.ranfn, prefix = "sm." .. smname .. "." .. carrier, enc = "aper", inner = true }
      for _, ch in ipairs(res.ch or {}) do render(sub, ptvb, pinfo, ch, c) end
    else fail(res) end
  elseif ctx.enc == "pb" and sm.pb and sm.carriers_pb and sm.carriers_pb[carrier] then
    local mname = sm.carriers_pb[carrier]
    local ok, res = pcall(decode_pb, sm.pb, mname, payload, 1, #payload, "", 0)
    if ok then
      local sub = item:add(e3ap, ptvb(), "Service model " .. smname .. ": " .. mname)
      local c = { ranfn = ctx.ranfn, prefix = "pb.sm." .. smname .. "." .. carrier, enc = "pb", inner = true }
      for _, ch in ipairs(res.ch or {}) do render(sub, ptvb, pinfo, ch, c) end
    else fail(res) end
  end
end

render = function(tree, tvb, pinfo, node, ctx)
  local key = fkey(ctx.prefix or "", node.path or "")
  local f = node.path and fields[key]
  local rng = safe_range(tvb, node.off or 0, node.len or 0)
  local k = node.k
  if k == "seq" or k == "msg" or k == "choice" or k == "list" then
    local label = node.n or ""
    if k == "choice" then label = label .. ": " .. tostring(node.alt)
    elseif k == "list" then label = label .. " (" .. tostring(node.v) .. " items)" end
    local item
    if f then item = tree:add(f, rng); item:set_text(label)
    else item = tree:add(e3ap, rng, label) end
    if node.unknown_ext then
      item:append_text(" [" .. node.unknown_ext .. " unknown extension addition(s) skipped]")
    end
    render_children(item, tvb, pinfo, node, ctx)
    return item
  elseif k == "int" then
    local item
    local v = node.v
    if f then
      local ft = ftypes[key]
      if ft == "u64" then item = tree:add(f, rng, UInt64.new(v & 0xFFFFFFFF, (v >> 32) & 0xFFFFFFFF))
      elseif ft == "i64" then item = tree:add(f, rng, Int64.new(v & 0xFFFFFFFF, (v >> 32) & 0xFFFFFFFF))
      else item = tree:add(f, rng, v) end
    else item = tree:add(e3ap, rng, tostring(node.n) .. ": " .. tostring(v)) end
    if node.n == "timestamp" and not ctx.inner and math.type(v) == "integer" and v >= 0 then
      tree:add(f_time, rng, NSTime.new(v // 1000000000, v % 1000000000))
    end
    return item
  elseif k == "bool" then
    if f then return tree:add(f, rng, node.v) end
    return tree:add(e3ap, rng, node.n .. ": " .. tostring(node.v))
  elseif k == "enum" then
    local item
    if f then item = tree:add(f, rng, node.v) else item = tree:add(e3ap, rng, node.n .. ": " .. tostring(node.v)) end
    return item
  elseif k == "oct" then
    local item
    local s = node.v
    if node.frag then
      -- X.691 fragments the octets with length bytes between them, so the original range is
      -- not the payload: show the reassembled bytes as a data source of their own
      local hex = s:gsub(".", function(c) return string.format("%02x", c:byte()) end)
      node.rt = ByteArray.new(hex):tvb("E3 payload (reassembled)")
      rng = node.rt()
    end
    if f then
      if #s == 0 then item = tree:add(f, safe_range(tvb, node.off, 0))
      else item = tree:add(f, rng) end
    else item = tree:add(e3ap, rng, node.n .. " (" .. #s .. " bytes)") end
    if not (node.rn and TEXT_REFS[node.rn]) and printable(s) then item:append_text(' ("' .. s .. '")') end
    if CARRIER[norm(node.n)] and #s > 0 then render_sm(item, tvb, pinfo, node, ctx) end
    return item
  elseif k == "unknown" then
    return tree:add(e3ap, rng, node.n .. " (unknown, wire type " .. tostring(node.v) .. ")")
  end
end

-- ------------------------------------------------------------------------ one PDU

local pdu_count, last_frame = 0, -1

local function set_info(pinfo, text)
  if last_frame ~= pinfo.number then pdu_count, last_frame = 0, pinfo.number end
  if pdu_count == 0 then pinfo.cols.info:set(text) else pinfo.cols.info:append(", " .. text) end
  pdu_count = pdu_count + 1
end

local function detect_encoding(s)
  if #s >= 2 and s:byte(1) == 0x7B and s:byte(#s) == 0x7D and s:find('"type"', 1, true) then
    return "json"
  end
  local e = e3ap.prefs.encoding
  if e == 2 then return "json" elseif e == 3 then return "pb" end
  return "aper"
end

local json_dissector = Dissector.get("json")

local function dissect_pdu(tvb, pinfo, tree, extra)
  pinfo.cols.protocol:set("E3AP")
  local s = tvb:raw()
  local enc = detect_encoding(s)
  local top = tree:add(e3ap, tvb(), "E3 Application Protocol (" .. (enc == "aper" and "APER" or enc == "pb" and "Protobuf" or "JSON") .. ")")

  if enc == "json" then
    local mtype = s:match('"type"%s*:%s*"([%w_]+)"') or "?"
    local mid = s:match('"id"%s*:%s*(%d+)')
    top:add(f_type, tvb(), mtype)
    set_info(pinfo, mtype .. (mid and (" id=" .. mid) or ""))
    if json_dissector then json_dissector:call(tvb, pinfo, top) end
    return
  end

  if enc == "aper" then
    if not aper_schema then top:add_proto_expert_info(ef_malformed, "APER schema not loaded"); return end
    local r = reader(s, 0)
    local ok, res = pcall(decode_aper, r, aper_schema.types, aper_schema.types[aper_schema.root], "", "E3-PDU")
    if not ok then
      top:add_proto_expert_info(ef_malformed, "APER decode failed: " .. tostring(res))
      set_info(pinfo, "E3AP (malformed)")
      return
    end
    local mtype, mid
    for _, ch in ipairs(res.ch) do
      if ch.n == "id" then mid = ch.v end
      if ch.n == "msg" then mtype = ch.alt end
    end
    top:add(f_type, tvb(), mtype or "?")
    set_info(pinfo, (mtype or "?") .. (mid and (" id=" .. mid) or ""))
    local ctx = { prefix = "", enc = "aper" }
    render_children(top, tvb, pinfo, res, ctx)
    if (r.p + 7) >> 3 < #s then
      top:add_proto_expert_info(ef_malformed, (#s - ((r.p + 7) >> 3)) .. " trailing byte(s) after the PDU")
    end
    return
  end

  if not pb_schema then top:add_proto_expert_info(ef_malformed, "Protobuf schema not loaded"); return end
  local ok, res = pcall(decode_pb, pb_schema, pb_schema.root, s, 1, #s, "", 0)
  if not ok then
    top:add_proto_expert_info(ef_malformed, "Protobuf decode failed: " .. tostring(res))
    set_info(pinfo, "E3AP (malformed)")
    return
  end
  local mtype, mid
  for _, ch in ipairs(res.ch) do
    if ch.n == "id" then mid = ch.v end
    if ch.k == "msg" then
      mtype = ch.n:gsub("_(%a)", function(c) return c:upper() end)
      mtype = mtype:gsub("^dapp", "dApp"):gsub("^xapp", "xApp")
    end
  end
  top:add(f_type, tvb(), mtype or "?")
  set_info(pinfo, (mtype or "?") .. (mid and (" id=" .. mid) or ""))
  render_children(top, tvb, pinfo, res, { prefix = "pb", enc = "pb" })
end

-- ------------------------------------------------------------------------ transports

local f_tcp_stream = Field.new("tcp.stream")
local f_sctp_sid = Field.new("sctp.data_sid")
local link_of_stream = {}

-- POSIX: 4-octet big-endian length, then the PDU
local function posix_len(tvb, pinfo, offset)
  local n = tvb(offset, 4):uint()
  if n == 0 or n > 262144 then return 4 end -- consume the prefix, flag it below
  return 4 + n
end

local function posix_pdu(tvb, pinfo, tree)
  local n = tvb(0, 4):uint()
  local sub = tree:add(e3ap, tvb(), "E3AP over TCP (length-prefixed)")
  sub:add(f_len, tvb(0, 4))
  if n == 0 or n > 262144 then
    sub:add_proto_expert_info(ef_malformed, "length prefix " .. n .. " is outside 1..262144")
    return
  end
  dissect_pdu(tvb(4):tvb(), pinfo, sub)
end

-- ZMQ: ZMTP 3.x frames; a 64-octet greeting opens every connection
local function zmtp_len(tvb, pinfo, offset)
  local avail = tvb:len() - offset
  local flags = tvb(offset, 1):uint()
  if flags == 0xFF then return 64 end
  if flags & 0x02 ~= 0 then
    if avail < 9 then return 9 end
    return 9 + tvb(offset + 1, 8):uint64():tonumber()
  end
  return 2 + tvb(offset + 1, 1):uint()
end

local function zmtp_unit(tvb, pinfo, tree)
  pinfo.cols.protocol:set("E3AP")
  tree = tree:add(e3ap, tvb(), "E3AP over TCP (ZMQ)")
  local flags = tvb(0, 1):uint()
  if flags == 0xFF then
    local sub = tree:add(f_zframe, tvb(), "greeting")
    sub:set_text("ZMTP greeting")
    if tvb:len() >= 12 then
      sub:append_text(string.format(", version %d.%d", tvb(10, 1):uint(), tvb(11, 1):uint()))
    end
    if tvb:len() >= 32 then
      sub:append_text(", mechanism " .. tvb(12, 20):stringz())
    end
    set_info(pinfo, "ZMTP greeting")
    return
  end
  local long = flags & 0x02 ~= 0
  local hdr = long and 9 or 2
  local body = tvb(hdr):tvb()
  local sub = tree:add(f_zframe, tvb(), "frame")
  sub:add(f_zmore, tvb(0, 1))
  if flags & 0x04 ~= 0 then
    local nlen = body:len() > 0 and body(0, 1):uint() or 0
    local name = (nlen > 0 and body:len() > nlen) and body(1, nlen):string() or "?"
    sub:set_text("ZMTP command " .. name)
    set_info(pinfo, "ZMTP " .. name)
    return
  end
  if body:len() == 0 then
    sub:set_text("ZMTP delimiter frame")
    return
  end
  if body:len() == 1 and body(0, 1):uint() <= 1 then
    sub:set_text("ZMTP subscription message (" .. (body(0, 1):uint() == 1 and "subscribe" or "cancel") .. ")")
    set_info(pinfo, "ZMQ subscription")
    return
  end
  sub:set_text("ZMTP message frame, " .. body:len() .. " octets")
  dissect_pdu(body, pinfo, sub)
end

local function choose_link(tvb, pinfo)
  local pref = e3ap.prefs.link
  if pref == 2 then return "zmq" elseif pref == 3 then return "posix" end
  local first = tvb(0, 1):uint()
  if first == 0xFF then return "zmq" end
  if tvb:len() >= 4 and first == 0 and tvb(1, 1):uint() == 0 then
    local n = tvb(0, 4):uint()
    if n >= 1 and n <= 262144 then return "posix" end
  end
  local sp, dp = pinfo.src_port, pinfo.dst_port
  if sp == 9991 or dp == 9991 or sp == 9999 or dp == 9999 then return "zmq" end
  return "zmq"
end

function e3ap.dissector(tvb, pinfo, tree)
  local sid = f_sctp_sid() -- present only when SCTP carries the payload
  if sid then
    local top = tree:add(e3ap, tvb(), "E3AP over SCTP")
    top:add(f_stream, tvb(0, 0), sid.value):set_generated()
    dissect_pdu(tvb, pinfo, top)
    return tvb:len()
  end

  local stream = f_tcp_stream()
  local key = stream and stream.value or -1
  local link = link_of_stream[key]
  if not link or e3ap.prefs.link ~= 1 then
    link = choose_link(tvb, pinfo)
    link_of_stream[key] = link
  end
  if link == "posix" then
    dissect_tcp_pdus(tvb, tree, 4, posix_len, posix_pdu, true)
  else
    dissect_tcp_pdus(tvb, tree, 2, zmtp_len, zmtp_unit, true)
  end
  return tvb:len()
end

DissectorTable.get("sctp.ppi"):add(E3AP_PPID, e3ap)
DissectorTable.get("sctp.port"):add(9990, e3ap) -- a sender that stamps no PPID

-- the dissector must exist before the port table can take it
apply_prefs()
