import Foundation
import AVFoundation

final class PurrAudio {
    private static let sampleRate = 48_000.0
    private static let loopSeconds = 4.0
    private static let breathSeconds = 2.45

    private var engine: AVAudioEngine?
    private var player: AVAudioPlayerNode?
    private var level: Float = 0
    private var silentSeconds: TimeInterval = 0
    var isStreaming: Bool { player != nil }

    static func pettingLevel(head: CGFloat, body: CGFloat) -> Float {
        max(0, min(1, (Float(max(head, body)) - 0.10) / 0.55))
    }

    // Match shared/PurrSynth.hpp, including the short fade at the loop seam.
    private static func breathGain(_ t: Double) -> Double {
        let phase = t / breathSeconds
        if phase < 0.46 {
            return (0.16 + 0.74 * pow(sin(.pi * phase / 0.46), 0.85)) * min(1, t / 0.01)
        }
        if phase < 0.52 { return 0.16 }
        if phase < 0.95 {
            return 0.16 + 0.84 * pow(sin(.pi * (phase - 0.52) / 0.43), 0.75)
        }
        return 0.16 * max(0, min(1, (breathSeconds - t) / 0.01))
    }

    func update(requestedLevel: Float, enabled: Bool, dt rawDt: TimeInterval, pauses: Bool) {
        let dt = max(0, min(0.25, rawDt))
        let target = enabled ? max(0, min(1, requestedLevel)) : 0
        let response: Float = target > level ? 8.0 : 3.6
        let smoothing = Float(1.0 - Foundation.exp(Double(-response) * dt))
        level += (target - level) * smoothing

        if player == nil && target > 0.015 { start(pauses: pauses) }
        guard let player else { return }
        player.volume = level * 0.24

        if target > 0.001 || level > 0.004 {
            silentSeconds = 0
        } else {
            silentSeconds += dt
            if silentSeconds >= 3 { stop() }
        }
    }

    func stop() {
        player?.stop()
        engine?.stop()
        player = nil
        engine = nil
        level = 0
        silentSeconds = 0
    }

    private func start(pauses: Bool) {
        guard player == nil,
              let format = AVAudioFormat(standardFormatWithSampleRate: Self.sampleRate, channels: 1),
              let buffer = makeLoop(format: format, pauses: pauses) else { return }

        let newEngine = AVAudioEngine()
        let newPlayer = AVAudioPlayerNode()
        newEngine.attach(newPlayer)
        newEngine.connect(newPlayer, to: newEngine.mainMixerNode, format: format)
        newPlayer.volume = 0
        newPlayer.scheduleBuffer(buffer, at: nil, options: [.loops])
        do {
            try newEngine.start()
            newPlayer.play()
            engine = newEngine
            player = newPlayer
            silentSeconds = 0
        } catch {
            NSLog("[KuroCat purr] Audio output failed to start: %@", error.localizedDescription)
            newPlayer.stop()
            newEngine.stop()
        }
    }

    private func makeLoop(format: AVAudioFormat, pauses: Bool) -> AVAudioPCMBuffer? {
        let count = Int((Self.sampleRate * (pauses ? Self.breathSeconds : Self.loopSeconds)).rounded())
        guard let buffer = AVAudioPCMBuffer(pcmFormat: format, frameCapacity: AVAudioFrameCount(count)),
              let output = buffer.floatChannelData?[0] else { return nil }
        buffer.frameLength = AVAudioFrameCount(count)

        let pi = Double.pi
        var peak: Float = 0
        for frame in 0..<count {
            let t = Double(frame) / Self.sampleRate
            let pulse = sin(2 * pi * 26.25 * t)
            let breath = pauses ? Self.breathGain(t) : 0.82 + 0.18 * sin(2 * pi * 0.25 * t - 0.7)
            let throat =
                  0.13 * pulse
                + 0.31 * sin(2 * pi * 52.50 * t + 0.18)
                + 0.20 * sin(2 * pi * 68.00 * t + 1.12)
                + 0.35 * sin(2 * pi * 78.75 * t + 0.46)
                + 0.16 * sin(2 * pi * 102.00 * t + 2.04)
                + 0.09 * sin(2 * pi * 131.25 * t + 0.91)
                + 0.055 * sin(2 * pi * 176.00 * t + 1.77)
            let texture =
                  0.020 * sin(2 * pi * 113.00 * t + 0.37)
                + 0.017 * sin(2 * pi * 157.00 * t + 2.31)
                + 0.014 * sin(2 * pi * 211.00 * t + 1.48)
                + 0.011 * sin(2 * pi * 277.00 * t + 5.02)
                + 0.008 * sin(2 * pi * 401.00 * t + 3.17)
            let sample = Float(tanh((throat * (0.88 + 0.12 * pulse) + texture) * breath * 1.18))
            output[frame] = sample
            peak = max(peak, abs(sample))
        }
        if peak > 0 {
            let gain = 0.72 / peak
            for frame in 0..<count { output[frame] *= gain }
        }
        return buffer
    }
}
