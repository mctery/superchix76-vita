import CoreGraphics
import Foundation
let a = CommandLine.arguments
guard a.count > 2, let pid = Int32(a[1]), let key = UInt16(a[2]) else { exit(2) }
if !CGPreflightPostEventAccess() { print("no permission to send keys"); exit(1) }
let source = CGEventSource(stateID: .hidSystemState)
for down in [true, false] {
    CGEvent(keyboardEventSource: source, virtualKey: key, keyDown: down)?.postToPid(pid)
    usleep(UInt32(a.count > 3 ? a[3] : "120") ?? 120 * 1000)
}
