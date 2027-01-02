// The map's solid triangles, listed by the tile-sized square they touch, seen from above.
import Foundation

typealias Point = SIMD3<Float>

func dot(_ a: Point, _ b: Point) -> Float { (a * b).sum() }
func cross(_ a: Point, _ b: Point) -> Point { Point(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x) }
func length(_ a: Point) -> Float { dot(a, a).squareRoot() }

struct Solid {
    private let corners: [Point]   // three for each triangle
    private let owner: [Int32]     // the object that each triangle belongs to, or none at all
    private var gone: Set<Int32> = []
    private let low: SIMD2<Float>, wide: Int, deep: Int, first: [Int32], listed: [Int32]
    private let spans: [SIMD2<Float>]  // the lowest and highest point of each listed triangle, with one unit of slack

    /// `low` is a corner of the ground in use, and the grid covers `wide` by `deep` tiles from there.
    init(corners: [Point], owner: [Int32] = [], low: SIMD2<Float>, wide: Int, deep: Int) {
        // One unit of slack, so that a line through a corner of the grid cannot slip between two squares.
        func squares(_ t: Int, _ visit: (Int) -> Void) {
            let a = corners[t * 3], b = corners[t * 3 + 1], c = corners[t * 3 + 2]
            func span(_ p: Float, _ q: Float, _ r: Float, _ origin: Float, _ count: Int) -> ClosedRange<Int>? {
                let lo = max(Int(((min(p, q, r) - 1 - origin) / Field.tile).rounded(.down)), 0)
                let hi = min(Int(((max(p, q, r) + 1 - origin) / Field.tile).rounded(.down)), count - 1)
                return lo <= hi ? lo...hi : nil
            }
            guard let x = span(a.x, b.x, c.x, low.x, wide), let y = span(a.y, b.y, c.y, low.y, deep) else { return }
            for i in x { for j in y { visit(i * deep + j) } }
        }
        var first = [Int32](repeating: 0, count: wide * deep + 1)
        for t in 0..<corners.count / 3 { squares(t) { first[$0 + 1] += 1 } }
        for i in 1..<first.count { first[i] += first[i - 1] }
        var next = first, listed = [Int32](repeating: 0, count: Int(first.last!))
        for t in 0..<corners.count / 3 { squares(t) { listed[Int(next[$0])] = Int32(t); next[$0] += 1 } }
        (self.corners, self.owner, self.low, self.wide, self.deep, self.first, self.listed) = (corners, owner, low, wide, deep, first, listed)
        spans = listed.map { let z = corners[Int($0) * 3..<Int($0) * 3 + 3].map(\.z); return SIMD2(z.min()! - 1, z.max()! + 1) }
    }

    private func there(_ t: Int) -> Bool { gone.isEmpty || !gone.contains(owner[t]) }

    /// Objects that reach into a ball.
    func objects(near p: Point, within r: Float) -> Set<Int> {
        func cells(_ at: Float, _ origin: Float, _ count: Int) -> ClosedRange<Int> {
            let a = min(max(Int(((at - r - origin) / Field.tile).rounded(.down)), 0), count - 1), b = Int(((at + r - origin) / Field.tile).rounded(.down))
            return a...max(a, min(b, count - 1))
        }
        var out: Set<Int> = []
        for x in cells(p.x, low.x, wide) { for y in cells(p.y, low.y, deep) {
            for k in Int(first[x * deep + y])..<Int(first[x * deep + y + 1]) {
                let t = Int(listed[k])
                guard !owner.isEmpty, there(t), !out.contains(Int(owner[t])) else { continue }
                // The nearest point of the triangle's box is close enough for a blast.
                let c = corners[t * 3..<t * 3 + 3], least = c.reduce(c.first!, pointwiseMin), most = c.reduce(c.first!, pointwiseMax)
                if length(pointwiseMin(pointwiseMax(p, least), most) - p) <= r { out.insert(Int(owner[t])) }
            }
        } }
        return out
    }

    /// Take an object away. Returns the box it filled, or nil if it had already gone.
    mutating func remove(_ object: Int) -> (low: Point, high: Point)? {
        let mine = owner.indices.filter { owner[$0] == Int32(object) }
        guard !mine.isEmpty, gone.insert(Int32(object)).inserted else { return nil }
        var box = (low: Point(repeating: .infinity), high: Point(repeating: -.infinity))
        for t in mine { for p in corners[t * 3..<t * 3 + 3] { box = (pointwiseMin(box.low, p), pointwiseMax(box.high, p)) } }
        return box
    }

    /// Whether nothing stands between two points.
    func clear(_ a: Point, _ b: Point) -> Bool { struck(a, b) == nil }

    /// The first thing on the way from one point to another: how far along it is, from 0 to 1, and which object it is.
    func struck(_ a: Point, _ b: Point, first wanted: Bool = false) -> (at: Float, object: Int)? {
        let way = b - a
        // Walk the squares under the line, one crossing at a time.
        var x = Int(((a.x - low.x) / Field.tile).rounded(.down)), y = Int(((a.y - low.y) / Field.tile).rounded(.down))
        let endX = Int(((b.x - low.x) / Field.tile).rounded(.down)), endY = Int(((b.y - low.y) / Field.tile).rounded(.down))
        let sx = way.x < 0 ? -1 : 1, sy = way.y < 0 ? -1 : 1
        func edge(_ cell: Int, _ sign: Int, _ origin: Float, _ from: Float, _ way: Float) -> Float {
            way == 0 ? .infinity : (origin + Float(cell + (sign > 0 ? 1 : 0)) * Field.tile - from) / way
        }
        var best: (at: Float, object: Int)?, reached: Float = 0
        let slack = abs(way.z) * 2 / max(abs(way.x) + abs(way.y), 2)
        for _ in 0...(abs(endX - x) + abs(endY - y)) {
            let leaveX = edge(x, sx, low.x, a.x, way.x), leaveY = edge(y, sy, low.y, a.y, way.y)
            if x >= 0, x < wide, y >= 0, y < deep {
                let cell = x * deep + y
                // The height of the line in this square passes most triangles by.
                let enter = min(max(reached, 0), 1), leave = min(leaveX, leaveY, 1), za = a.z + way.z * enter, zb = a.z + way.z * max(leave, enter)
                let under = min(za, zb) - slack, over = max(za, zb) + slack
                for k in Int(first[cell])..<Int(first[cell + 1]) where spans[k].x <= over && spans[k].y >= under {
                    let t = Int(listed[k])
                    guard let at = crossing(t, a, way), there(t), at < best?.at ?? .infinity else { continue }
                    best = (at, owner.isEmpty ? -1 : Int(owner[t]))
                    if !wanted { return best }
                }
            }
            // A triangle can reach past this square, so a hit only counts once nothing nearer can follow.
            if let best, best.at <= min(leaveX, leaveY) { return best }
            reached = min(leaveX, leaveY)
            if leaveX < leaveY { x += sx } else { y += sy }
        }
        return best
    }

    private func crossing(_ t: Int, _ a: Point, _ way: Point) -> Float? {
        let p = corners[t * 3], u = corners[t * 3 + 1] - p, v = corners[t * 3 + 2] - p
        let h = cross(way, v), det = dot(u, h)
        if abs(det) < 1e-6 { return nil }
        let s = a - p, x = dot(s, h) / det
        if x < 0 || x > 1 { return nil }
        let q = cross(s, u), y = dot(way, q) / det
        if y < 0 || x + y > 1 { return nil }
        let at = dot(v, q) / det
        return at > 0.001 && at < 0.999 ? at : nil
    }

    /// Where an upright line meets the map, lowest first. `slope` is 1 for level ground and 0 for a wall.
    func heights(x px: Float, y py: Float) -> [(z: Float, slope: Float)] {
        let x = Int(((px - low.x) / Field.tile).rounded(.down)), y = Int(((py - low.y) / Field.tile).rounded(.down))
        guard x >= 0, x < wide, y >= 0, y < deep else { return [] }
        let cell = x * deep + y
        return listed[Int(first[cell])..<Int(first[cell + 1])].compactMap { t -> (z: Float, slope: Float)? in
            let t = Int(t), a = corners[t * 3], b = corners[t * 3 + 1] - a, c = corners[t * 3 + 2] - a
            let dx = px - a.x, dy = py - a.y, area = b.x * c.y - b.y * c.x
            guard abs(area) > 1e-5, there(t) else { return nil }
            let v = (dx * c.y - dy * c.x) / area, w = (b.x * dy - b.y * dx) / area
            guard v >= -1e-5, w >= -1e-5, v + w <= 1 + 1e-5 else { return nil }
            return (a.z + b.z * v + c.z * w, abs(area) / length(cross(b, c)))
        }.sorted { $0.z < $1.z }
    }
}
