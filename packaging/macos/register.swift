import AppKit
import UniformTypeIdentifiers
let ws = NSWorkspace.shared
let apk = URL(fileURLWithPath: "/usr/local/lib/apksim/demo.apk")
let app = URL(fileURLWithPath: "/Applications/ApkSim.app")
let type = try apk.resourceValues(forKeys:[.contentTypeKey]).contentType!
print(type.identifier)
guard type.preferredFilenameExtension == "apk" else { exit(2) }
ws.setDefaultApplication(at:app, toOpen:type) { error in
 if let error = error { print(error); exit(1) }
 print(ws.urlForApplication(toOpen:apk)?.path ?? "unknown")
 exit(0)
}
RunLoop.main.run()
