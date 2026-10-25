--# selene: allow(unused_variable)
--# selene: allow(unscoped_variables)
---@meta

-- Shapes returned by the published native modules; see globals.lua for the baseline.

---@class SrcNativeEndpoint
---@field address string IPv4 address text.
---@field port integer UDP port.

---@class SrcNativePacket: SrcNativeEndpoint
---@field data string Complete received datagram, including its SRC magic/envelope.

---@class SrcNativeDrainResult
---@field packets SrcNativePacket[] Accepted-size IPv4 datagrams with the SRC magic prefix.
---@field vanillaPending boolean True when the next queued datagram is not an SRC packet.
---@field drained integer Number consumed, including skipped SRC packets; at most 32.
