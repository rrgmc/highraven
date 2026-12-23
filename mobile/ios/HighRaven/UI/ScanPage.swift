import AVFoundation
import Accessibility
import Board
import SwiftUI

/// Reads a collector's code with the camera. What a code leads to is decided in `CodeScan`, as the
/// simulator has no camera.
struct ScanPage: View {
    let found: (PairingTarget) -> Void

    @State private var scan = CodeScan()
    @State private var camera = Camera()
    /// Why the camera shows nothing.
    @State private var trouble: String?

    var body: some View {
        VStack(spacing: 0) {
            if Camera.device == nil {
                Reading {
                    Explanation("There is no camera to scan with. Go back and type the address.")
                }
            } else {
                CameraPicture(camera: camera)
                    .ignoresSafeArea(edges: .horizontal)
                    .accessibilityHidden(true)
                Text(words)
                    .frame(maxWidth: .infinity, minHeight: 44)
                    .multilineTextAlignment(.center)
                    .padding(16)
            }
        }
        .navigationTitle("Scan the code")
        .navigationBarTitleDisplayMode(.inline)
        .keepsScreenOn()
        .task {
            for await news in camera.run() {
                switch news {
                case .text(let text): if let target = scan.saw(text) { found(target) }
                case .isShared:
                    trouble =
                        "Another app beside High Raven keeps the camera from it. Let High Raven "
                        + "fill the screen, or go back and type the address."
                case .isBusy: trouble = "The camera gives no picture now. Go back and type the address."
                case .works: trouble = nil
                }
            }
        }
        .onChange(of: words) { AccessibilityNotification.Announcement(words).post() }
    }

    private var words: String {
        trouble ?? scan.hint?.words ?? "Hold the camera at the code that the collector shows."
    }
}

/// The camera at the back, and what it reads. It works while somebody listens.
final class Camera: NSObject, AVCaptureMetadataOutputObjectsDelegate, @unchecked Sendable {
    enum News: Sendable {
        /// The text of a code that is in the picture.
        case text(String)
        case works
        /// Not beside another app, on most iPads.
        case isShared
        case isBusy
    }

    static var device: AVCaptureDevice? {
        .default(.builtInWideAngleCamera, for: .video, position: .back) ?? .default(for: .video)
    }

    let session = AVCaptureSession()
    // The rest only on this queue, as starting takes a while.
    private let queue = DispatchQueue(label: "highraven.camera")
    private var tell: AsyncStream<News>.Continuation?

    /// Once.
    func run() -> AsyncStream<News> {
        let (news, tell) = AsyncStream.makeStream(of: News.self, bufferingPolicy: .bufferingNewest(8))
        let center = NotificationCenter.default
        let watching = [
            center.addObserver(forName: AVCaptureSession.wasInterruptedNotification, object: session, queue: nil) {
                let key = AVCaptureSessionInterruptionReasonKey
                let reason = ($0.userInfo?[key] as? Int).flatMap(AVCaptureSession.InterruptionReason.init)
                tell.yield(reason == .videoDeviceNotAvailableWithMultipleForegroundApps ? .isShared : .isBusy)
            },
            center.addObserver(forName: AVCaptureSession.interruptionEndedNotification, object: session, queue: nil) {
                _ in tell.yield(.works)
            },
            center.addObserver(forName: AVCaptureSession.runtimeErrorNotification, object: session, queue: nil) {
                [weak self] in
                tell.yield(.isBusy)
                // The system has started its part again. After any other error it would only fail again.
                let error = $0.userInfo?[AVCaptureSessionErrorKey] as? AVError
                if error?.code == .mediaServicesWereReset { self?.start() }
            },
        ]
        nonisolated(unsafe) let observers = watching
        tell.onTermination = { [weak self] _ in
            for observer in observers { center.removeObserver(observer) }
            self?.stop()
        }
        queue.async { [self] in
            self.tell = tell
            if !setUp() { tell.yield(.isBusy) }
            session.startRunning()
        }
        return news
    }

    private func start() {
        queue.async { [self] in
            guard tell != nil else { return }
            session.startRunning()
            if session.isRunning { tell?.yield(.works) }
        }
    }

    private func stop() {
        queue.async { [self] in
            tell = nil
            session.stopRunning()
        }
    }

    private func setUp() -> Bool {
        session.beginConfiguration()
        defer { session.commitConfiguration() }
        let output = AVCaptureMetadataOutput()
        guard let device = Self.device, let input = try? AVCaptureDeviceInput(device: device),
            session.canAddInput(input), session.canAddOutput(output)
        else { return false }
        session.addInput(input)
        session.addOutput(output)
        output.setMetadataObjectsDelegate(self, queue: queue)
        guard output.availableMetadataObjectTypes.contains(.qr) else { return false }
        output.metadataObjectTypes = [.qr]
        if session.isMultitaskingCameraAccessSupported { session.isMultitaskingCameraAccessEnabled = true }
        return true
    }

    func metadataOutput(
        _ output: AVCaptureMetadataOutput, didOutput objects: [AVMetadataObject], from connection: AVCaptureConnection
    ) {
        for case let code as AVMetadataMachineReadableCodeObject in objects {
            if let text = code.stringValue { tell?.yield(.text(text)) }
        }
    }
}

/// What the camera sees, upright however the device is held.
private struct CameraPicture: UIViewRepresentable {
    let camera: Camera

    final class Picture: UIView {
        override class var layerClass: AnyClass { AVCaptureVideoPreviewLayer.self }
        private var coordinator: AVCaptureDevice.RotationCoordinator?
        private var watching: NSKeyValueObservation?

        func show(_ camera: Camera) {
            guard let layer = layer as? AVCaptureVideoPreviewLayer, let device = Camera.device else { return }
            layer.session = camera.session
            layer.videoGravity = .resizeAspectFill
            let coordinator = AVCaptureDevice.RotationCoordinator(device: device, previewLayer: layer)
            self.coordinator = coordinator
            watching = coordinator.observe(\.videoRotationAngleForHorizonLevelPreview, options: [.initial, .new]) {
                [weak self] _, _ in
                Task { @MainActor in self?.turn() }
            }
        }

        override func layoutSubviews() {
            super.layoutSubviews()
            turn()
        }

        private func turn() {
            guard let coordinator, let connection = (layer as? AVCaptureVideoPreviewLayer)?.connection else { return }
            let angle = coordinator.videoRotationAngleForHorizonLevelPreview
            if connection.isVideoRotationAngleSupported(angle) { connection.videoRotationAngle = angle }
        }
    }

    func makeUIView(context: Context) -> Picture {
        let picture = Picture()
        picture.backgroundColor = .black
        picture.show(camera)
        return picture
    }

    func updateUIView(_ picture: Picture, context: Context) {}
}
