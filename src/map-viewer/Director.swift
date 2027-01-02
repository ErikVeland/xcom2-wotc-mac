// Points the camera. It looks down on the squad while the player plans, and moves in close for aiming and for shots.
import Foundation

struct View {
    var eye: Point, ahead: Point, spread: Float  // `ahead` has length one, and `spread` is the width of the view in degrees
    static func from(_ eye: Point, to: Point, spread: Float) -> View { View(eye: eye, ahead: (to - eye) / max(length(to - eye), 1), spread: spread) }
    func mixed(with other: View, _ t: Float) -> View {
        let way = ahead + (other.ahead - ahead) * t
        return View(eye: eye + (other.eye - eye) * t, ahead: way / max(length(way), 0.001), spread: spread + (other.spread - spread) * t)
    }
}

struct Director {
    /// Speeds are for each second, and turns are in degrees until they are used.
    private enum Limit {
        static let zoom: ClosedRange<Float> = -0.75...1, zoomStep: Float = 0.25, zoomSpeed: Float = 3
        static let near: Float = 1256, far: Float = 1344      // distance at zoom 0, and what zoom 1 adds
        static let turnSpeed: Float = 400, scroll: Float = 2000, follow: Float = 3000
        static let storey: Float = 256, blend: Float = 0.75
    }
    var battleViews = true
    private(set) var target: Point, turn: Float = 48.5, tilt: Float = 38, zoom: Float = 0
    private var turnGoal: Float = 48.5, zoomGoal: Float = 0, goal: Point?
    private var floor: Int?                     // the storey that the player chose to look at, or none
    private var old: View?, since: Float = 1    // the view being left, and how long ago that began
    private var last: Scene?, close: View?

    /// What is going on, as far as the camera cares.
    enum Scene: Equatable { case plan, aim(Int, Int), fire(Int, Int), hit(Int, Int, fell: Bool) }

    init(at target: Point) { self.target = target }

    // MARK: What the player asks for

    mutating func turn(quarters: Int) { turnGoal = (turnGoal / 90).rounded() * 90 + 48.5 - 90 * (48.5 / 90 as Float).rounded() + Float(quarters) * 90 }
    mutating func turn(by degrees: Float, tilt more: Float) { turnGoal += degrees; turn += degrees; tilt = min(max(tilt + more, 15), 80) }
    mutating func zoom(steps: Float) { zoomGoal = min(max(zoomGoal + steps * Limit.zoomStep, Limit.zoom.lowerBound), Limit.zoom.upperBound) }
    mutating func scroll(ahead: Float, side: Float, _ dt: Float) {
        guard ahead != 0 || side != 0 else { return }
        goal = nil
        let a = turn * .pi / 180
        target += (Point(cos(a), sin(a), 0) * ahead + Point(-sin(a), cos(a), 0) * side) * Limit.scroll * dt
        target = pointwiseMax(pointwiseMin(target, Point(4800, 4800, 4000)), Point(-4032, -4032, -100))
    }
    mutating func look(at p: Point) { goal = Point(p.x, p.y, (p.z / Limit.storey).rounded(.down) * Limit.storey) }
    /// Look one storey higher or lower. Above the roofs, everything shows again.
    mutating func storey(_ by: Int) {
        let next = (floor ?? 4) + by
        floor = next > 3 ? nil : max(next, 0)
    }

    // MARK: What it shows

    private var plan: View {
        let a = turn * .pi / 180, b = tilt * .pi / 180, ahead = Point(cos(a) * cos(b), sin(a) * cos(b), -sin(b))
        return View(eye: target - ahead * (Limit.near + Limit.far * zoom), ahead: ahead, spread: 60)
    }

    /// Move on by one frame. `dt` is in seconds.
    mutating func advance(_ dt: Float, _ stage: Stage) -> View {
        if let focus = stage.takeFocus() { look(at: focus) }
        func near(_ value: inout Float, _ goal: Float, _ most: Float) { value += min(max((goal - value) * min(dt * 9, 1), -most * dt), most * dt) }
        near(&turn, turnGoal, Limit.turnSpeed)
        near(&zoom, zoomGoal, Limit.zoomSpeed)
        if let goal {
            let gap = goal - target, far = length(gap)
            if far < 2 { self.goal = nil } else { target += gap / far * min(far * min(dt * 5, 1), Limit.follow * dt) }
        }
        since += dt
        let scene = battleViews ? stage.scene : .plan
        if scene != last {
            let before = current
            close = closeUp(scene, stage)
            // Coming in to aim and going back up are smooth. Everything else is a cut.
            switch (last, scene) {
            case (_, .aim), (_, .plan): (old, since) = (last == nil ? nil : before, 0)
            default: (old, since) = (nil, 1)
            }
            last = scene
        }
        return current
    }
    private var current: View {
        let now = close ?? plan, t = min(since / Limit.blend, 1)
        guard let old, t < 1 else { return now }
        return old.mixed(with: now, t * t * (3 - 2 * t))
    }
    var isClose: Bool { close != nil }

    /// Everything above this height is lifted off: what the player chose, or the storeys over the soldier who is indoors.
    func cut(_ stage: Stage) -> Float {
        if close != nil { return 1e6 }
        if let floor { return Float(floor + 1) * Limit.storey }
        let p = stage.shown[stage.chosen]
        return stage.battle.field.clear(p + Point(0, 0, 120), p + Point(0, 0, 1200)) ? 1e6 : ((p.z / Limit.storey).rounded(.down) + 1) * Limit.storey
    }

    /// The best of several close views, or nil when something is in the way of them all.
    private func closeUp(_ scene: Scene, _ stage: Stage) -> View? {
        let up = Point(0, 0, 1), field = stage.battle.field
        func frame(_ a: Int, _ b: Int) -> (Point, Point, Point, Point, Float) {
            let from = stage.shown[a], to = stage.shown[b], gap = Point(to.x - from.x, to.y - from.y, 0), far = max(length(gap), 1), way = gap / far
            return (from, to, way, Point(-way.y, way.x, 0), far)
        }
        func best(_ views: [View], _ see: [Point]) -> View? {
            // The first ones are liked most, so a later one has to see more.
            let rated = views.enumerated().map { k, v in (v, Float(see.filter { field.clear(v.eye, $0) }.count) - Float(k) * 0.01) }
            guard let top = rated.max(by: { $0.1 < $1.1 }), top.1 > Float(see.count) - 0.9 else { return nil }
            return top.0
        }
        switch scene {
        case .plan: return nil
        case .aim(let a, let b), .fire(let a, let b):
            // Behind the shooter, over one shoulder or the other.
            let (from, to, way, side, _) = frame(a, b), goal = to + up * 80
            let views = [(150, 62, 128), (150, -62, 128), (215, 95, 140), (215, -95, 140), (190, 50, 185), (190, -50, 185)].map { (back: Float, out: Float, high: Float) in
                View.from(from - way * back + side * out + up * high, to: goal + side * out * 0.3, spread: 50)
            }
            return best(views, [from + up * 105, goal])
        case .hit(_, let b, fell: true):
            // Beside the one who falls, from the shooter's side.
            let (_, to, way, side, _) = frame(a(of: scene), b), goal = to + up * 60
            let views = [(200, 170, 110), (200, -170, 110), (60, 260, 130), (60, -260, 130), (-180, 200, 150), (-180, -200, 150)].map { (back: Float, out: Float, high: Float) in
                View.from(to - way * back + side * out + up * high, to: goal, spread: 50)
            }
            return best(views, [goal])
        case .hit(let a, let b, fell: false):
            // In front of the shooter and to one side, looking back.
            let (from, _, way, side, far) = frame(a, b), goal = from + up * 95
            guard far > 400 else { return nil }
            let views = [(185, 80, 105), (185, -80, 105), (230, 150, 125), (230, -150, 125)].map { (out: Float, across: Float, high: Float) in
                View.from(from + way * out + side * across + up * high, to: goal, spread: 50)
            }
            return best(views, [goal])
        }
    }
    private func a(of scene: Scene) -> Int { if case .hit(let a, _, _) = scene { a } else { 0 } }

    /// Objects that hide the chosen soldier or the enemy in aim, so they can be left out of the picture.
    func inTheWay(_ view: View, _ stage: Stage) -> Set<Int> {
        guard close == nil else { return [] }
        var out: Set<Int> = []
        for u in [stage.chosen, stage.aimed].compactMap({ $0 }) where stage.standing[u] {
            for high in [45, 105] as [Float] {
                let end = stage.shown[u] + Point(0, 0, high)
                var from = view.eye
                for _ in 0..<8 {
                    guard let hit = stage.battle.field.struck(from, end) else { break }
                    if hit.object >= 0 { out.insert(hit.object) }
                    let way = end - from
                    from += way * hit.at + way / max(length(way), 1) * 4
                    if length(end - from) < 30 { break }
                }
            }
        }
        return out
    }
}
