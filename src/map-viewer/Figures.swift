// Soldiers: which clip each one plays, and the bone matrices for the moment that is on screen.
import Foundation

/// One kind of soldier, as pack.py stores it.
struct Look: Decodable {
    let name: String
    let bones: [Int]       // place in the pack, frames, bones in each frame
    let clips: [[Float]]   // first frame, number of frames and seconds, in the order of Clip
    let speed: Float       // how fast the run clip covers ground
    let climb: Float       // and how fast the climbing clip goes up
    let shots: [Float]     // when the weapon goes off in the fire clip
    let muzzle: [Float]    // where its barrel ends at the first shot
    let draws: [[Int]]     // material, first index, number of indices
}
enum Clip: Int { case idle, run, fire, fall, climb }

/// What one soldier's body is doing. A new clip fades in over the old one.
struct Motion {
    static let fade: Float = 0.15, turning: Float = 11
    private(set) var clip = Clip.idle, time: Float, old: (clip: Clip, time: Float)?, mixed: Float = 1
    private(set) var heading: Float, goal: Float

    init(heading: Float, time: Float) { (self.heading, goal, self.time) = (heading, heading, time) }

    mutating func play(_ next: Clip) {
        if next == clip, next != .fire { return }
        if let back = old, back.clip == next, next != .fire {  // the old clip is still fading out, so pick it up again
            (old, clip, time, mixed) = ((clip, time), next, back.time, 1 - mixed)
        } else { (old, clip, time, mixed) = ((clip, time), next, 0, 0) }
    }

    mutating func face(_ way: Point) { if abs(way.x) + abs(way.y) > 0.01 { goal = atan2(way.y, way.x) } }

    mutating func advance(_ dt: Float, _ look: Look) {
        time += dt
        mixed = min(mixed + dt / Self.fade, 1)
        if mixed == 1 { old = nil } else { old?.time += dt }
        let left = remainder(goal - heading, 2 * .pi), step = dt * Self.turning
        heading = abs(left) <= step ? goal : heading + (left < 0 ? -step : step)
        if clip == .fire, time >= look.clips[clip.rawValue][2] { play(.idle) }
    }

    /// The two stored frames around a moment, and how far it is between them.
    static func frames(_ clip: Clip, _ time: Float, _ look: Look) -> (Int, Int, Float) {
        let c = look.clips[clip.rawValue], last = c[1] - 1, loops = clip == .idle || clip == .run || clip == .climb
        let turn = time / c[2], at = (loops ? turn - turn.rounded(.down) : min(turn, 1)) * last
        let low = min(at.rounded(.down), last), high = min(low + 1, last)
        return (Int(c[0] + low), Int(c[0] + high), at - low)
    }
}

/// One soldier to draw.
struct Figure { let look: Int, at: Point, motion: Motion }

extension Figure {
    /// A point of the body's own space, in the world.
    static func turned(_ p: Point, _ heading: Float) -> Point {
        Point(p.x * cos(heading) - p.y * sin(heading), p.x * sin(heading) + p.y * cos(heading), p.z)
    }

    /// Mix the stored matrices for this moment, move them into the world, and write three rows for each bone.
    func write(_ look: Look, from stored: UnsafePointer<SIMD4<Float>>, to out: UnsafeMutablePointer<SIMD4<Float>>) {
        let bones = look.bones[2], (a, b, t) = Motion.frames(motion.clip, motion.time, look), m = motion.mixed
        var parts = [(a * bones * 3, (1 - t) * m), (b * bones * 3, t * m)]
        if let old = motion.old {
            let (a, b, t) = Motion.frames(old.clip, old.time, look)
            parts += [(a * bones * 3, (1 - t) * (1 - m)), (b * bones * 3, t * (1 - m))]
        }
        let c = cos(motion.heading), s = sin(motion.heading)
        for i in stride(from: 0, to: bones * 3, by: 3) {
            var x = SIMD4<Float>.zero, y = x, z = x
            for (first, weight) in parts { x += stored[first + i] * weight; y += stored[first + i + 1] * weight; z += stored[first + i + 2] * weight }
            out[i] = x * c - y * s + SIMD4(0, 0, 0, at.x)
            out[i + 1] = x * s + y * c + SIMD4(0, 0, 0, at.y)
            out[i + 2] = z + SIMD4(0, 0, 0, at.z)
        }
    }
}
