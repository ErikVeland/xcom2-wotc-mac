// The ground a battle is fought on: standing places, the steps between them, and what blocks a line of sight.
import Foundation

typealias Point = SIMD3<Float>

func dot(_ a: Point, _ b: Point) -> Float { (a * b).sum() }
func cross(_ a: Point, _ b: Point) -> Point { Point(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x) }
func length(_ a: Point) -> Float { dot(a, a).squareRoot() }

struct Place {
    var position: Point
    var step: [Int]   // the neighbour on each side (+x, +y, -x, -y), or -1
    var cover: [Int]  // 0 none, 1 half, 2 full
}

/// Shortest ways from one place to everything within a limit.
struct Reach {
    var cost: [Int: Float] = [:], from: [Int: Int] = [:]

    func route(to i: Int) -> [Int] {
        guard cost[i] != nil else { return [] }
        var out = [i]
        while let j = from[out.last!] { out.append(j) }
        return out.reversed()
    }
}

final class Field {
    static let tile: Float = 96, eye: Float = 112, chest: Float = 84
    static let sides = [Point(1, 0, 0), Point(0, 1, 0), Point(-1, 0, 0), Point(0, -1, 0)]
    let places: [Place], links: [[(to: Int, cost: Float)]]
    private let corners: [Point]  // three for each triangle
    private let low: SIMD2<Float>, wide: Int, deep: Int, first: [Int32], listed: [Int32]

    init(places: [Place], triangles: [Point]) {
        (self.places, corners) = (places, triangles)
        // Straight steps, and diagonal ones where both ways round the corner are open.
        links = places.map { p in
            var out = p.step.filter { $0 >= 0 }.map { (to: $0, cost: Float(1)) }
            for a in 0..<4 {
                let b = (a + 1) % 4
                guard p.step[a] >= 0, p.step[b] >= 0 else { continue }
                let far = places[p.step[a]].step[b]
                if far >= 0, far == places[p.step[b]].step[a] { out.append((far, Float(2).squareRoot())) }
            }
            return out
        }
        // Triangles are listed by the tile-sized square they touch, seen from above.
        let xs = places.map(\.position.x), ys = places.map(\.position.y)
        let low = SIMD2((xs.min() ?? 0) - Self.tile, (ys.min() ?? 0) - Self.tile)
        let wide = Int(((xs.max() ?? 0) - low.x) / Self.tile) + 2, deep = Int(((ys.max() ?? 0) - low.y) / Self.tile) + 2
        func squares(_ t: Int, _ visit: (Int) -> Void) {
            let a = triangles[t * 3], b = triangles[t * 3 + 1], c = triangles[t * 3 + 2]
            func span(_ p: Float, _ q: Float, _ r: Float, _ origin: Float, _ count: Int) -> ClosedRange<Int>? {
                let lo = max(Int(((min(p, q, r) - origin) / Self.tile).rounded(.down)), 0)
                let hi = min(Int(((max(p, q, r) - origin) / Self.tile).rounded(.down)), count - 1)
                return lo <= hi ? lo...hi : nil
            }
            guard let x = span(a.x, b.x, c.x, low.x, wide), let y = span(a.y, b.y, c.y, low.y, deep) else { return }
            for i in x { for j in y { visit(i * deep + j) } }
        }
        var first = [Int32](repeating: 0, count: wide * deep + 1)
        for t in 0..<triangles.count / 3 { squares(t) { first[$0 + 1] += 1 } }
        for i in 1..<first.count { first[i] += first[i - 1] }
        var next = first, listed = [Int32](repeating: 0, count: Int(first.last!))
        for t in 0..<triangles.count / 3 { squares(t) { listed[Int(next[$0])] = Int32(t); next[$0] += 1 } }
        (self.low, self.wide, self.deep, self.first, self.listed) = (low, wide, deep, first, listed)
    }

    func reach(from start: Int, limit: Float, blocked: Set<Int> = []) -> Reach {
        var out = Reach(), open = [start]
        out.cost[start] = 0
        while !open.isEmpty {
            let k = open.indices.min { out.cost[open[$0]]! < out.cost[open[$1]]! }!
            let i = open.remove(at: k), base = out.cost[i]!
            for (j, c) in links[i] where base + c <= limit && !blocked.contains(j) && base + c < out.cost[j] ?? .infinity {
                if out.cost[j] == nil { open.append(j) }
                out.cost[j] = base + c
                out.from[j] = i
            }
        }
        return out
    }

    /// Whether nothing stands between two points.
    func clear(_ a: Point, _ b: Point) -> Bool {
        let way = b - a
        // Walk the squares under the line, one crossing at a time.
        var x = Int(((a.x - low.x) / Self.tile).rounded(.down)), y = Int(((a.y - low.y) / Self.tile).rounded(.down))
        let endX = Int(((b.x - low.x) / Self.tile).rounded(.down)), endY = Int(((b.y - low.y) / Self.tile).rounded(.down))
        let sx = way.x < 0 ? -1 : 1, sy = way.y < 0 ? -1 : 1
        func edge(_ cell: Int, _ sign: Int, _ origin: Float, _ from: Float, _ way: Float) -> Float {
            way == 0 ? .infinity : (origin + Float(cell + (sign > 0 ? 1 : 0)) * Self.tile - from) / way
        }
        for _ in 0...(abs(endX - x) + abs(endY - y)) {
            if x >= 0, x < wide, y >= 0, y < deep {
                let cell = x * deep + y
                for k in Int(first[cell])..<Int(first[cell + 1]) where hits(Int(listed[k]), a, way) { return false }
            }
            if edge(x, sx, low.x, a.x, way.x) < edge(y, sy, low.y, a.y, way.y) { x += sx } else { y += sy }
        }
        return true
    }

    private func hits(_ t: Int, _ a: Point, _ way: Point) -> Bool {
        let p = corners[t * 3], u = corners[t * 3 + 1] - p, v = corners[t * 3 + 2] - p
        let h = cross(way, v), det = dot(u, h)
        if abs(det) < 1e-6 { return false }
        let s = a - p, x = dot(s, h) / det
        if x < 0 || x > 1 { return false }
        let q = cross(s, u), y = dot(way, q) / det
        if y < 0 || x + y > 1 { return false }
        let at = dot(v, q) / det
        return at > 0.001 && at < 0.999
    }

    func distance(_ a: Int, _ b: Int) -> Float { length(places[a].position - places[b].position) / Self.tile }

    /// The cover a place gives against someone elsewhere: 0 none, 1 half, 2 full. A wall shelters from everyone beyond it.
    /// `angle` is how far that person stands from the line of the wall, in degrees, so a small one is nearly a flank.
    func shelter(at i: Int, from j: Int) -> (cover: Int, angle: Float, side: Int) {
        let way = places[j].position - places[i].position, far = length(Point(way.x, way.y, 0))
        var best = (cover: 0, angle: Float(0), side: 0)
        for side in 0..<4 where places[i].cover[side] > 0 {
            let beyond = dot(Self.sides[side], way)
            guard beyond > Self.tile / 2 else { continue }
            let found = (cover: places[i].cover[side], angle: asin(min(beyond / far, 1)) * 180 / .pi, side: side)
            if (found.cover, found.angle) > (best.cover, best.angle) { best = found }
        }
        return best
    }

    /// Whether a low wall goes on past the next tile towards someone, which leaves no gap to shoot through.
    func extends(_ i: Int, side: Int, towards j: Int) -> Bool {
        let way = places[j].position - places[i].position
        let along = [(side + 1) % 4, (side + 3) % 4].max { dot(Self.sides[$0], way) < dot(Self.sides[$1], way) }!
        let next = places[i].step[along]
        return next >= 0 && places[next].cover[side] == 1
    }

    /// Someone behind cover can lean out to the side, so those places count for seeing and being seen.
    private func leans(_ i: Int, towards j: Int) -> [Point] {
        let p = places[i], way = places[j].position - p.position
        var out = [p.position]
        for side in 0..<4 where p.cover[side] > 0 && dot(Self.sides[side], way) > 0 {
            for next in [(side + 1) % 4, (side + 3) % 4] where p.step[next] >= 0 { out.append(places[p.step[next]].position) }
        }
        return out
    }

    /// `running` is for a target on the move, which cannot lean.
    func sees(_ i: Int, _ j: Int, within tiles: Float, running: Bool = false) -> Bool {
        if distance(i, j) > tiles { return false }
        let eye = Point(0, 0, Self.eye), chest = Point(0, 0, Self.chest), theirs = running ? [places[j].position] : leans(j, towards: i)
        return leans(i, towards: j).contains { a in theirs.contains { clear(a + eye, $0 + chest) || clear(a + eye, $0 + eye) } }
    }
}
