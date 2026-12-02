import CoreGraphics
import Foundation
// Prints the CGWindowID of the on-screen Cemu window (layer 0) that belongs to the given process id, so
// screencapture -l grabs only the Cemu instance we started and never another session's window.
// usage: cemu_window_id <pid>
guard CommandLine.arguments.count > 1, let pid = Int(CommandLine.arguments[1]) else { exit(2) }
let opts: CGWindowListOption = [.optionOnScreenOnly, .excludeDesktopElements]
guard let list = CGWindowListCopyWindowInfo(opts, kCGNullWindowID) as? [[String: Any]] else { exit(1) }
for w in list {
    if (w[kCGWindowOwnerPID as String] as? Int) == pid, (w[kCGWindowLayer as String] as? Int) == 0,
       let id = w[kCGWindowNumber as String] as? Int { print(id); exit(0) }
}
exit(1)
