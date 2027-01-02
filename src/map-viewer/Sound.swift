// What a battle sounds like: which sound goes with which moment. Speaker.swift plays them.
import Foundation

/// The names under which pack.py stores the sounds.
enum Cue: String, CaseIterable {
    case rifle, enemyRifle, hit, miss, throwing, blast, crash, step, rung, reload, watch, hunker, plant, fallen
    case select, refuse, ourTurn, enemyTurn, won, lost
    case sayMove, sayFire, sayReload, sayWatch, sayGrenade, sayHurt, sayKill, sayFound, enemyAlert, enemyHurt
}
/// The loops that go on under everything else.
enum Mood: String, CaseIterable { case calm, fight }

/// One sound to play: where it is, or nowhere for the player's own ears, and how many seconds from now.
struct Heard: Equatable {
    let cue: Cue, at: Point?, after: Float
    init(_ cue: Cue, at: Point? = nil, after: Float = 0) { (self.cue, self.at, self.after) = (cue, at, after) }
}

/// Counts out footsteps and the rungs of a ladder along the way.
struct Tread {
    static let stride: Float = 84, rung: Float = 40
    private var left: Float = 0
    /// Whether a foot comes down within this distance.
    mutating func moves(_ far: Float, climbing: Bool) -> Bool {
        left -= far
        guard left <= 0 else { return false }
        left = climbing ? Self.rung : Self.stride
        return true
    }
}
