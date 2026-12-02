import CoreGraphics
import Foundation
// Prints the CGWindowID of the first on-screen Cemu window (layer 0), so screencapture -l can grab only that window.
let opts: CGWindowListOption = [.optionOnScreenOnly, .excludeDesktopElements]
guard let list = CGWindowListCopyWindowInfo(opts, kCGNullWindowID) as? [[String: Any]] else { exit(1) }
for w in list {
    if (w[kCGWindowOwnerName as String] as? String) == "Cemu", (w[kCGWindowLayer as String] as? Int) == 0,
       let id = w[kCGWindowNumber as String] as? Int { print(id); exit(0) }
}
exit(1)
