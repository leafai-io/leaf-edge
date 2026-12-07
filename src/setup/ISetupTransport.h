#pragma once

// ── ISetupTransport ───────────────────────────────────────────────────────────
//
// Provisioning channel abstraction — the inbound/outbound channel used to
// configure a device before it enters normal operation.
//
// Implementations:
//   SerialSetupTransport  — USB serial, human or JSON tool mode (current)
//   BLESetupTransport     — BLE characteristic, mobile app (future)
//
// run() is intentionally blocking: the device must not enter normal operation
// until provisioning is complete. Implementations loop until the user/tool
// sends "done" and the transport calls SetupHandler::handleDone() + reboot().

class ISetupTransport {
public:
    virtual ~ISetupTransport() = default;
    virtual void run() = 0;
};
