--# selene: allow(unused_variable)
--# selene: allow(unscoped_variables)
---@meta

-- Metadata for published rs_utils 86abbc1508d32e691fec46516eb8b5a8f0711984.
-- Load these declarations alongside RosaServerCore's base server API metadata.
-- These modules run on the server, not in the sandboxed client Lua runtime.
-- require("librosaserver_src_integration") returns srcIntegrationNative.
-- require("libminiz") returns miniz. Annotate require locals as SrcIntegrationNative
-- or SrcMiniz when the language server cannot infer the native module return type.
-- Neither library starts the SRC integration runtime on its own.

---Native helper module, installed by require("librosaserver_src_integration").
---Requires reported game version 38.4 (38e); this guard does not verify binary identity.
---Loading also extends itemTypes access to slot 255 and vehicleTypes to slot 127.
---Extended slots are valid only when mass > 0; indexed access to empty slots throws.
---The higher-level integration uses item slots only through 254.
---@class SrcIntegrationNative
srcIntegrationNative = {}

---Call the native ITM loader. No file validation or success result is provided.
---@param index integer Item type index, 0-255.
---@param path string Nonempty server filesystem path; not a logical client manifest key.
function srcIntegrationNative.loadITM(index, path) end

---Call the native IT3 loader. No file validation or success result is provided.
---@param index integer Item type index, 0-255.
---@param path string Nonempty server filesystem path.
function srcIntegrationNative.loadIT3(index, path) end

---Call the native SBV loader. No file validation or success result is provided.
---@param index integer Vehicle type index, 0-127.
---@param model string Nonempty native model name, normally without directory or .sbv suffix.
function srcIntegrationNative.loadSBV(index, model) end

---Zero custom item slots 46-255. Existing Lua references point at the cleared memory.
---Use only during controlled initialization/reset, before active items depend on them.
function srcIntegrationNative.clearCustomItemTypeSlots() end

---Zero custom vehicle slots 17-127. Existing Lua references point at the cleared memory.
---Use only during controlled initialization/reset, before active vehicles depend on them.
function srcIntegrationNative.clearCustomVehicleTypeSlots() end

---Run native vehicle setup. This does not fill the complete vehicle definition.
---@param index integer Vehicle type index, 0-127.
---@param initialWheelFlags integer Initial native wheel flags.
---@param wheelRadius number Wheel radius passed to native setup.
---@param wheelMass number Wheel mass passed to native setup.
function srcIntegrationNative.setupVehicleTypeNew(index, initialWheelFlags, wheelRadius, wheelMass) end

---Run the native object-weight setup for a vehicle type.
---@param index integer Vehicle type index, 0-127.
function srcIntegrationNative.setupObjectTypeWeight(index) end

---Generate 16 random bytes encoded as 32 lowercase hexadecimal characters.
---@return string token
function srcIntegrationNative.randomToken() end

---Send through the game's existing UDP socket. Throws on invalid arguments or socket errors.
---@param address string IPv4 address text.
---@param port integer Destination port, 1-65535.
---@param bytes string Complete datagram payload, 1-1200 bytes.
---@return integer sent Sent byte count, or 0 for EAGAIN/EWOULDBLOCK. This is not a delivery receipt.
function srcIntegrationNative.sendPacket(address, port, bytes) end

---Consume at most 32 datagrams starting with 7DFPSRCU; stop before a normal game packet.
---Oversized SRC datagrams are consumed but omitted from packets. No protocol/token validation
---beyond the magic prefix takes place here; integration validates the returned bytes.
---@return SrcNativeDrainResult result
function srcIntegrationNative.drainSrcPackets() end

---Shared game UDP socket counters. sndbuf/rcvbuf are the kernel-granted sizes (0 until the socket is first used).
---@return {eagain: integer, sndbuf: integer, rcvbuf: integer} stats eagain counts SRC sendPacket calls that hit EAGAIN/EWOULDBLOCK.
function srcIntegrationNative.udpStats() end

---Read the sender endpoint of the game packet currently being processed.
---Use in packet handling; this is not a persistent authenticated player binding.
---@return SrcNativeEndpoint endpoint
function srcIntegrationNative.currentPacketEndpoint() end

---ZIP module, installed and returned by require("libminiz").
---@class SrcMiniz
miniz = {}

---Options for miniz.createZip.
---@class SrcMinizCreateOptions
---@field level? integer Compression level 0-10 (0 stores). Default 10 (MZ_BEST_COMPRESSION).
---@field store? string[] Lowercase extensions such as ".png" whose entries are stored (level 0). Matching is case-insensitive.

---Create an in-memory ZIP. Keys are archive paths and values are byte strings.
---Entries are added sorted by name (byte order) with a fixed 1980-01-01 00:00:00 timestamp,
---so identical inputs give byte-identical archives.
---Throws on conversion, invalid options, or miniz failure. The full input and output occupy memory.
---@param files table<string, string>
---@param options? SrcMinizCreateOptions
---@return string archive ZIP bytes, not a filesystem path.
function miniz.createZip(files, options) end

---Extract ZIP bytes into memory; directory entries are omitted.
---Duplicate entry names overwrite earlier values. No path policy is enforced; validate names
---before writing untrusted output to disk. Without maxTotalSize there is no expansion limit.
---Throws on conversion or miniz failure, or when the declared total uncompressed size exceeds maxTotalSize.
---@param archive string Complete ZIP bytes, not a filesystem path.
---@param maxTotalSize? integer Optional limit in bytes on the summed declared uncompressed size.
---@return table<string, string> files Archive paths mapped to byte strings.
function miniz.extractZip(archive, maxTotalSize) end
