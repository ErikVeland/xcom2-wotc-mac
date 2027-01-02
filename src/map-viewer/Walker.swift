// One marker that walks over the map's standing places, with its reach, route and cover drawn as flat shapes.
import simd

struct Place {
    var position: SIMD3<Float>
    var step: [Int]   // the neighbour on each side (+x, +y, -x, -y), or -1
    var cover: [Int]  // 0 none, 1 half, 2 full
}

final class Walker {
    static let tile: Float = 96, walk: Float = 12, dash: Float = 24, speed: Float = 420
    private static let sides: [SIMD3<Float>] = [SIMD3(1, 0, 0), SIMD3(0, 1, 0), SIMD3(-1, 0, 0), SIMD3(0, -1, 0)]
    let places: [Place]
    var target: Int?, visible = true
    private(set) var at: Int
    private var position: SIMD3<Float>, queue: [Int] = []
    private var cost: [Float] = [], from: [Int] = []

    init?(places: [Place], start: SIMD2<Float>) {
        guard !places.isEmpty else { return nil }
        (self.places, at, position) = (places, 0, .zero)
        at = nearest(start)!
        position = places[at].position
        measure()
    }

    /// The closest place on the ground that has somewhere to go.
    func nearest(_ p: SIMD2<Float>) -> Int? {
        places.indices.filter { places[$0].step.contains { $0 >= 0 } }.min { a, b in
            func far(_ i: Int) -> Float { simd_distance(SIMD2(places[i].position.x, places[i].position.y), p) + abs(places[i].position.z) }
            return far(a) < far(b)
        } ?? places.indices.first
    }

    /// Straight steps, and diagonal ones where both ways round the corner are open.
    private func neighbours(_ i: Int) -> [(Int, Float)] {
        let s = places[i].step
        var out = s.filter { $0 >= 0 }.map { ($0, Float(1)) }
        for a in 0..<4 {
            let b = (a + 1) % 4
            guard s[a] >= 0, s[b] >= 0 else { continue }
            let far = places[s[a]].step[b]
            if far >= 0, far == places[s[b]].step[a] { out.append((far, Float(2).squareRoot())) }
        }
        return out
    }

    /// Shortest ways from the marker to everything within a dash.
    private func measure() {
        cost = Array(repeating: .infinity, count: places.count)
        from = Array(repeating: -1, count: places.count)
        cost[at] = 0
        var open: Set<Int> = [at]
        while let i = open.min(by: { cost[$0] < cost[$1] }) {
            open.remove(i)
            for (j, c) in neighbours(i) where cost[i] + c < cost[j] && cost[i] + c <= Self.dash {
                cost[j] = cost[i] + c; from[j] = i; open.insert(j)
            }
        }
    }

    private func route(to i: Int) -> [Int] {
        guard cost[i].isFinite else { return [] }
        var out = [i]
        while let j = out.last, from[j] >= 0 { out.append(from[j]) }
        return out.reversed()
    }

    func go() {
        guard queue.isEmpty, let target else { return }
        queue = Array(route(to: target).dropFirst())
    }

    func advance(_ dt: Float) {
        var left = dt * Self.speed
        while left > 0, let next = queue.first {
            let way = places[next].position - position, far = simd_length(way)
            if far > left { position += way / far * left; return }
            position = places[next].position; at = next; left -= far
            queue.removeFirst()
            if queue.isEmpty { measure() }
        }
    }

    /// The reachable place under a ray from the eye.
    func pick(from eye: SIMD3<Float>, along ray: SIMD3<Float>, below cut: Float) -> Int? {
        var best = Float.infinity, found: Int?
        for (i, p) in places.enumerated() where cost[i].isFinite && p.position.z < cut {
            let t = (p.position.z - eye.z) / ray.z
            guard t > 0, t < best else { continue }
            let off = abs(eye + ray * t - p.position)
            if max(off.x, off.y) <= Self.tile / 2 { best = t; found = i }
        }
        return found
    }

    func marks() -> [Mark] {
        var out = body()
        guard visible, queue.isEmpty else { return out }
        func flat(_ c: SIMD3<Float>, _ x: SIMD3<Float>, _ y: SIMD3<Float>, _ colour: SIMD4<Float>) {
            out.append(Mark(corner: SIMD4(c - (x + y) / 2, 0), along: SIMD4(x, 0), up: SIMD4(y, 0), colour: colour))
        }
        let lift = SIMD3<Float>(0, 0, 3)
        for (i, p) in places.enumerated() where cost[i].isFinite {
            let near = cost[i] <= Self.walk
            flat(p.position + lift, SIMD3(88, 0, 0), SIMD3(0, 88, 0), near ? SIMD4(0.1, 0.6, 1, 0.22) : SIMD4(1, 0.75, 0.1, 0.18))
        }
        guard let target, cost[target].isFinite else { return out }
        let path = route(to: target)
        for (a, b) in zip(path, path.dropFirst()) {
            let p = places[a].position, way = places[b].position - p, across = simd_normalize(SIMD3(-way.y, way.x, 0)) * 10
            flat(p + way / 2 + lift * 2, way, across, SIMD4(1, 1, 1, 0.9))
        }
        // Shields stand at the target's edges: half height for half cover, tall for full cover.
        for (side, cover) in places[target].cover.enumerated() where cover > 0 {
            let out = Self.sides[side], edge = places[target].position + out * 42
            flat(edge + SIMD3(0, 0, cover == 1 ? 30 : 56), SIMD3(-out.y, out.x, 0) * 60, SIMD3(0, 0, cover == 1 ? 52 : 104), SIMD4(0.2, 0.85, 1, 0.75))
        }
        return out
    }

    /// A plain figure: a soldier-sized box with lighter and darker sides.
    private func body() -> [Mark] {
        let wide: Float = 36, tall: Float = 128, base = position + SIMD3(0, 0, 2)
        let walls = Self.sides.enumerated().map { i, out -> Mark in
            let along = SIMD3(-out.y, out.x, 0) * wide, shade = Float(0.55) + Float(i % 2) * 0.25
            return Mark(corner: SIMD4(base + out * wide / 2 - along / 2, 0), along: SIMD4(along, 0), up: SIMD4(0, 0, tall, 0),
                        colour: SIMD4(0.15 * shade, 0.45 * shade, shade, 1))
        }
        return walls + [Mark(corner: SIMD4(base + SIMD3(-wide / 2, -wide / 2, tall), 0), along: SIMD4(wide, 0, 0, 0),
                             up: SIMD4(0, wide, 0, 0), colour: SIMD4(0.3, 0.7, 1, 1))]
    }
}
