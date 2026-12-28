// Sends a key or a click to one process alone, so that nothing reaches the app in front.
//   send <pid> key <code>
//   send <pid> click|rightclick <x> <y>
import CoreGraphics
import Foundation

let words = CommandLine.arguments
let pid = pid_t(words[1])!
let source = CGEventSource(stateID: .privateState)
switch words[2] {
case "key":
    for down in [true, false] {
        CGEvent(keyboardEventSource: source, virtualKey: CGKeyCode(words[3])!, keyDown: down)!.postToPid(pid)
        usleep(30000)
    }
default:
    let isRight = words[2] == "rightclick"
    let at = CGPoint(x: Double(words[3])!, y: Double(words[4])!)
    let types: [CGEventType] = isRight ? [.rightMouseDown, .rightMouseUp] : [.leftMouseDown, .leftMouseUp]
    for type in types {
        CGEvent(mouseEventSource: source, mouseType: type, mouseCursorPosition: at, mouseButton: isRight ? .right : .left)!
            .postToPid(pid)
        usleep(30000)
    }
}
