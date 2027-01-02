// Plays the sounds that pack.py stored, placed around the camera.
import AVFoundation

final class Speaker {
    private static let voices = 24, reach: Float = 400  // places for sounds at one moment, and the distance at which they grow faint
    private let engine = AVAudioEngine(), space = AVAudioEnvironmentNode()
    private var players: [AVAudioPlayerNode] = [], next = 0
    private var loops: [Mood: AVAudioPlayerNode] = [:], sounds: [String: [AVAudioPCMBuffer]] = [:], last: [String: Int] = [:]
    private var waiting: [Heard] = []

    /// `stored` lists, for each name, the place in the pack, the frames and the rate of each variant. All are 16-bit, one channel.
    init?(_ stored: [String: [[Int]]], in data: Data) {
        guard !stored.isEmpty else { return nil }
        for (name, variants) in stored { sounds[name] = variants.compactMap { Self.buffer($0, data) } }
        guard let format = AVAudioFormat(standardFormatWithSampleRate: 48000, channels: 1) else { return nil }
        engine.attach(space)
        engine.connect(space, to: engine.mainMixerNode, format: nil)
        space.distanceAttenuationParameters.referenceDistance = Self.reach
        func player(to end: AVAudioNode) -> AVAudioPlayerNode {
            let p = AVAudioPlayerNode()
            engine.attach(p)
            engine.connect(p, to: end, format: format)
            return p
        }
        players = (0..<Self.voices).map { _ in player(to: space) }
        for mood in Mood.allCases where sounds[mood.rawValue]?.isEmpty == false {
            let p = player(to: engine.mainMixerNode)
            p.volume = 0
            loops[mood] = p
        }
        do { try engine.start() } catch { print("No sound:", error.localizedDescription); return nil }
        players.forEach { $0.play() }
        for (mood, p) in loops { p.scheduleBuffer(sounds[mood.rawValue]![0], at: nil, options: .loops); p.play() }
    }

    /// One variant at 48,000 samples a second.
    private static func buffer(_ v: [Int], _ data: Data) -> AVAudioPCMBuffer? {
        let (at, frames, rate) = (v[0], v[1], Double(v[2])), count = Int(Double(frames) * 48000 / rate)
        guard frames > 1, count > 0, let format = AVAudioFormat(standardFormatWithSampleRate: 48000, channels: 1),
              let out = AVAudioPCMBuffer(pcmFormat: format, frameCapacity: AVAudioFrameCount(count)) else { return nil }
        out.frameLength = AVAudioFrameCount(count)
        data.withUnsafeBytes { raw in
            func sample(_ i: Int) -> Float { Float(raw.loadUnaligned(fromByteOffset: at + min(i, frames - 1) * 2, as: Int16.self)) / 32768 }
            for i in 0..<count {
                let t = Double(i) * rate / 48000, k = Int(t), part = Float(t - Double(k))
                out.floatChannelData![0][i] = sample(k) * (1 - part) + sample(k + 1) * part
            }
        }
        return out
    }

    /// Call once for each frame. `ahead` is where the camera looks.
    func advance(_ dt: Float, new: [Heard], mood: Mood, eye: Point, ahead: Point) {
        space.listenerPosition = AVAudio3DPoint(x: eye.x, y: eye.z, z: eye.y)  // its second axis is up
        space.listenerVectorOrientation = AVAudio3DVectorOrientation(forward: AVAudio3DVector(x: ahead.x, y: ahead.z, z: ahead.y), up: AVAudio3DVector(x: 0, y: 1, z: 0))
        for (name, p) in loops { p.volume += min(max((name == mood ? 0.5 : 0) - p.volume, -dt / 2), dt / 2) }
        waiting += new
        waiting = waiting.compactMap { h in
            if h.after > 0 { return Heard(h.cue, at: h.at, after: h.after - dt) }
            play(h, eye, ahead)
            return nil
        }
    }

    private func play(_ h: Heard, _ eye: Point, _ ahead: Point) {
        let name = h.cue.rawValue
        guard let all = sounds[name], !all.isEmpty else { return }
        var k = Int.random(in: 0..<all.count)
        if all.count > 1, k == last[name] { k = (k + 1) % all.count }  // never the same one twice in a row
        last[name] = k
        let p = players[next], at = h.at ?? eye + ahead * 100
        next = (next + 1) % players.count
        p.stop()
        p.position = AVAudio3DPoint(x: at.x, y: at.z, z: at.y)
        p.scheduleBuffer(all[k])
        p.play()
    }
}
