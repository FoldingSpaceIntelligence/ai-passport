import Foundation
import CoreBluetooth
import AppKit

let serviceUUID = CBUUID(string: "0000FFFF-0000-1000-8000-00805F9B34FB")
let writeUUID = CBUUID(string: "0000FF01-0000-1000-8000-00805F9B34FB")
let notifyUUID = CBUUID(string: "0000FF02-0000-1000-8000-00805F9B34FB")

func emit(_ value: [String: Any]) {
    guard JSONSerialization.isValidJSONObject(value),
          let data = try? JSONSerialization.data(withJSONObject: value) else { return }
    FileHandle.standardOutput.write(data)
    FileHandle.standardOutput.write(Data([0x0a]))
}

final class Bridge: NSObject, CBCentralManagerDelegate, CBPeripheralDelegate {
    var central: CBCentralManager!
    var peripherals: [String: CBPeripheral] = [:]
    var target: CBPeripheral?
    var writeChar: CBCharacteristic?
    var notifyChar: CBCharacteristic?
    var pendingConnect: Int?
    var pendingWrite: Int?
    var scanTimer: Timer?

    override init() {
        super.init()
        central = CBCentralManager(delegate: self, queue: .main,
            options: [CBCentralManagerOptionShowPowerAlertKey: false])
    }

    func stateName(_ state: CBManagerState) -> String {
        switch state {
        case .poweredOn: return "poweredOn"
        case .poweredOff: return "poweredOff"
        case .unauthorized: return "unauthorized"
        case .unsupported: return "unsupported"
        case .resetting: return "resetting"
        default: return "unknown"
        }
    }

    func centralManagerDidUpdateState(_ central: CBCentralManager) {
        emit(["event": "state", "state": stateName(central.state)])
    }

    func centralManager(_ central: CBCentralManager, didDiscover peripheral: CBPeripheral,
                        advertisementData: [String: Any], rssi RSSI: NSNumber) {
        let name = (advertisementData[CBAdvertisementDataLocalNameKey] as? String) ?? peripheral.name ?? ""
        let upper = name.uppercased()
        guard upper.hasPrefix("BLUFI") || peripheral.name?.uppercased().hasPrefix("BLUFI") == true else { return }
        let id = peripheral.identifier.uuidString
        peripherals[id] = peripheral
        emit(["event": "device", "id": id, "name": name, "rssi": RSSI.intValue])
    }

    func centralManager(_ central: CBCentralManager, didConnect peripheral: CBPeripheral) {
        target = peripheral
        peripheral.delegate = self
        peripheral.discoverServices([serviceUUID])
    }

    func centralManager(_ central: CBCentralManager, didFailToConnect peripheral: CBPeripheral, error: Error?) {
        let message = error?.localizedDescription ?? "connect failed"
        if let id = pendingConnect { emit(["id": id, "ok": false, "error": message]) ; pendingConnect = nil }
        emit(["event": "error", "message": message])
    }

    func centralManager(_ central: CBCentralManager, didDisconnectPeripheral peripheral: CBPeripheral, error: Error?) {
        guard peripheral.identifier.uuidString == target?.identifier.uuidString else { return }
        writeChar = nil
        notifyChar = nil
        if let id = pendingConnect { emit(["id": id, "ok": false, "error": "device disconnected"]) ; pendingConnect = nil }
        emit(["event": "disconnected", "error": error?.localizedDescription ?? ""])
    }

    func peripheral(_ peripheral: CBPeripheral, didDiscoverServices error: Error?) {
        if let error = error { failConnect(error.localizedDescription); return }
        guard let service = peripheral.services?.first(where: { $0.uuid == serviceUUID }) else {
            failConnect("BLUFI service FFFF not found"); return
        }
        peripheral.discoverCharacteristics([writeUUID, notifyUUID], for: service)
    }

    func peripheral(_ peripheral: CBPeripheral, didDiscoverCharacteristicsFor service: CBService, error: Error?) {
        if let error = error { failConnect(error.localizedDescription); return }
        writeChar = service.characteristics?.first(where: { $0.uuid == writeUUID })
        notifyChar = service.characteristics?.first(where: { $0.uuid == notifyUUID })
        guard writeChar != nil, let notifyChar = notifyChar else {
            failConnect("BLUFI write/notify characteristics not found"); return
        }
        peripheral.setNotifyValue(true, for: notifyChar)
    }

    func peripheral(_ peripheral: CBPeripheral, didUpdateNotificationStateFor characteristic: CBCharacteristic, error: Error?) {
        if let error = error { failConnect(error.localizedDescription) }
        guard error == nil, characteristic.uuid == notifyUUID, let writeChar = writeChar,
              let id = pendingConnect else { return }
        pendingConnect = nil
        emit(["id": id, "ok": true, "event": "ready", "name": peripheral.name ?? "",
              "writeWithoutResponse": writeChar.properties.contains(.writeWithoutResponse),
              "writeWithResponse": writeChar.properties.contains(.write)])
    }

    func peripheral(_ peripheral: CBPeripheral, didUpdateValueFor characteristic: CBCharacteristic, error: Error?) {
        if let error = error { emit(["event": "error", "message": error.localizedDescription]); return }
        guard let value = characteristic.value else { return }
        emit(["event": "notification", "data": value.base64EncodedString()])
    }

    func peripheral(_ peripheral: CBPeripheral, didWriteValueFor characteristic: CBCharacteristic, error: Error?) {
        guard let id = pendingWrite else { return }
        pendingWrite = nil
        if let error = error { emit(["id": id, "ok": false, "error": error.localizedDescription]) }
        else { emit(["id": id, "ok": true]) }
    }

    func failConnect(_ message: String) {
        if let id = pendingConnect { emit(["id": id, "ok": false, "error": message]); pendingConnect = nil }
        emit(["event": "error", "message": message])
    }

    func stopScan() {
        central.stopScan()
        scanTimer?.invalidate()
        scanTimer = nil
    }

    func handle(_ command: [String: Any]) {
        let id = command["id"] as? Int
        let cmd = command["cmd"] as? String ?? ""
        switch cmd {
        case "scan_start":
            guard central.state == .poweredOn else {
                if let id = id { emit(["id": id, "ok": false, "error": "bluetooth state \(stateName(central.state))"]) }
                return
            }
            stopScan()
            peripherals.removeAll()
            let seconds = max(2.0, min(20.0, (command["durationMs"] as? Double ?? 6000.0) / 1000.0))
            scanTimer = Timer.scheduledTimer(withTimeInterval: seconds, repeats: false) { [weak self] _ in
                self?.stopScan()
                emit(["event": "scan_done"])
            }
            central.scanForPeripherals(withServices: nil,
                options: [CBCentralManagerScanOptionAllowDuplicatesKey: false])
            if let id = id { emit(["id": id, "ok": true]) }
        case "scan_stop":
            stopScan()
            if let id = id { emit(["id": id, "ok": true]) }
            emit(["event": "scan_done"])
        case "connect":
            guard central.state == .poweredOn else {
                if let id = id { emit(["id": id, "ok": false, "error": "bluetooth state \(stateName(central.state))"]) }
                return
            }
            guard let deviceId = command["deviceId"] as? String, let peripheral = peripherals[deviceId] else {
                if let id = id { emit(["id": id, "ok": false, "error": "device not found; scan again"]) }
                return
            }
            if let old = target { central.cancelPeripheralConnection(old) }
            pendingConnect = id
            target = peripheral
            central.connect(peripheral, options: nil)
        case "write":
            guard let peripheral = target, let characteristic = writeChar, let raw = command["data"] as? String,
                  let data = Data(base64Encoded: raw) else {
                if let id = id { emit(["id": id, "ok": false, "error": "bad write command"]) }
                return
            }
            let without = command["withoutResponse"] as? Bool ?? characteristic.properties.contains(.writeWithoutResponse)
            if without {
                peripheral.writeValue(data, for: characteristic, type: .withoutResponse)
                if let id = id { emit(["id": id, "ok": true]) }
            } else {
                pendingWrite = id
                peripheral.writeValue(data, for: characteristic, type: .withResponse)
            }
        case "disconnect":
            if let peripheral = target { central.cancelPeripheralConnection(peripheral) }
            target = nil; writeChar = nil; notifyChar = nil
            if let id = id { emit(["id": id, "ok": true]) }
        case "quit":
            stopScan()
            if let peripheral = target { central.cancelPeripheralConnection(peripheral) }
            exit(0)
        default:
            if let id = id { emit(["id": id, "ok": false, "error": "unknown command"]) }
        }
    }
}

let app = NSApplication.shared
app.setActivationPolicy(.accessory)
let bridge = Bridge()
let input = FileHandle.standardInput
var buffer = Data()

input.readabilityHandler = { handle in
    let chunk = handle.availableData
    if chunk.isEmpty {
        DispatchQueue.main.async { bridge.stopScan(); exit(0) }
        return
    }
    DispatchQueue.main.sync {
        buffer.append(chunk)
        while let newline = buffer.firstIndex(of: 0x0a) {
            let line = buffer.prefix(upTo: newline)
            buffer.removeSubrange(...newline)
            if let object = try? JSONSerialization.jsonObject(with: Data(line)) as? [String: Any] {
                bridge.handle(object)
            }
        }
    }
}

app.run()
