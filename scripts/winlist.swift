// winlist <owner> [process id]: ids of that app's windows, largest first.
import AppKit
let all = CGWindowListCopyWindowInfo([.optionAll], kCGNullWindowID) as! [[String: Any]]
let want = CommandLine.arguments[1].lowercased()
let process = CommandLine.arguments.count > 2 ? Int(CommandLine.arguments[2]) : nil
var found: [(Int, Double)] = []
for w in all where (w["kCGWindowOwnerName"] as? String ?? "").lowercased().contains(want) {
    if let p = process, (w["kCGWindowOwnerPID"] as? Int) != p { continue }
    let b = w["kCGWindowBounds"] as! [String: Any]; let a = (b["Width"] as! Double) * (b["Height"] as! Double)
    if a > 40000 { found.append((w["kCGWindowNumber"] as! Int, a)) }
}
for f in found.sorted(by: { $0.1 > $1.1 }) { print(f.0) }
