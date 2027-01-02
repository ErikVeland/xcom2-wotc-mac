// The ground a battle is fought on: standing places, the steps between them, and what blocks a line of sight.
import Foundation

struct Place {
    var position: Point
    var step: [Int]   // the neighbour on each side (+x, +y, -x, -y), or -1
    var cover: [Int]  // 0 none, 1 half, 2 full
    var climb = [-1, -1, -1, -1]  // the neighbour reached by climbing over or onto something low or by dropping down, or -1
    var open = true   // false once its floor has been destroyed
}

/// A ladder or a pipe that soldiers climb: where it meets the ground, and the spot on the next tile that it leads to.
struct Ladder { let foot, head: Point }

/// Shortest ways from one place to everything within a limit.
struct Reach {
    var cost: [Int: Float] = [:], from: [Int: Int] = [:]
    private var detour: [Int: [Int]] = [:]

    func route(to i: Int) -> [Int] {
        if let detour = detour[i] { return detour }
        guard cost[i] != nil else { return [] }
        var out = [i]
        while let j = from[out.last!] { out.append(j) }
        return out.reversed()
    }

    /// Go another way to every place that `other` reaches as well.
    mutating func prefer(_ other: Reach, unless same: (Int) -> Bool) {
        for (i, c) in other.cost where cost[i] != nil && !same(i) { (cost[i], detour[i]) = (c, other.route(to: i)) }
    }
}

final class Field {
    static let tile: Float = 96, eye: Float = 112, chest: Float = 84
    static let sides = [Point(1, 0, 0), Point(0, 1, 0), Point(-1, 0, 0), Point(0, -1, 0)]
    /// Heights in map units. The game keeps its own tile data, so these limits are estimates from the drawn meshes.
    private enum Limit {
        static let level: Float = 64      // the game's unit of height: a soldier walks or climbs up one at most
        static let over: Float = 32       // how far apart the floors on both sides of something climbed over may be
        static let drop: Float = 640      // the furthest way down
        static let bottom: Float = -64    // the ground is near 0; backdrop sheets lie further down
        static let headroom: Float = 130  // clear height needed above a floor
        static let storey: Float = 256    // climbing a ladder costs one step for each of these, and coming down always costs one
        static let low: Float = 44, high: Float = 108  // an obstacle this far above the floor gives half or full cover
    }
    private(set) var places: [Place], links: [[(to: Int, cost: Float)]] = []
    private let health: [Int]  // of each object: the least damage in one blow that destroys it, or 0 if nothing does
    private var solid: Solid
    private let corner: SIMD2<Float>, wide: Int, deep: Int  // the ground that is surveyed, in tiles
    private var columns: [[Int]] = []                       // the places on each tile
    private let ladders: [Ladder]
    private(set) var rungs: [(low: Int, high: Int, at: Point)] = []  // the two places that each usable ladder joins

    /// Work out the standing places, cover and steps of a map from its solid triangles. `owner` names the object of each triangle.
    init(triangles: [Point], owner: [Int32] = [], health: [Int] = [], ladders: [Ladder] = [], corner: SIMD2<Float>, wide: Int, deep: Int) {
        (self.corner, self.wide, self.deep, self.health, self.ladders, places) = (corner, wide, deep, health, ladders, [])
        solid = Solid(corners: triangles, owner: owner, low: corner - Self.tile, wide: wide + 2, deep: deep + 2)
        columns = Array(repeating: [], count: wide * deep)
        survey(0..<wide, 0..<deep)
    }

    /// The same ground, to be changed without changing this one.
    init(copying other: Field) {
        (places, links, solid, health, ladders, rungs) = (other.places, other.links, other.solid, other.health, other.ladders, other.rungs)
        (corner, wide, deep, columns) = (other.corner, other.wide, other.deep, other.columns)
    }

    /// Become what a copy of this ground has become.
    func take(_ other: Field) { (places, links, solid, rungs, columns) = (other.places, other.links, other.solid, other.rungs, other.columns) }

    /// A made-up ground with its places already known.
    init(places: [Place], triangles: [Point]) {
        (self.places, health, ladders) = (places, [], [])
        let xs = places.map(\.position.x), ys = places.map(\.position.y)
        corner = SIMD2(xs.min() ?? 0, ys.min() ?? 0) - Self.tile / 2
        (wide, deep) = (Int(((xs.max() ?? 0) - corner.x) / Self.tile) + 1, Int(((ys.max() ?? 0) - corner.y) / Self.tile) + 1)
        solid = Solid(corners: triangles, low: corner - Self.tile, wide: wide + 2, deep: deep + 2)
        links = places.indices.map(ways)
    }

    /// Straight steps, and diagonal ones where both ways round the corner are open.
    private func ways(_ i: Int) -> [(to: Int, cost: Float)] {
        let step = places[i].step
        var out = (step + places[i].climb).filter { $0 >= 0 }.map { (to: $0, cost: Float(1)) }
        for a in 0..<4 {
            let b = (a + 1) % 4
            guard step[a] >= 0, step[b] >= 0 else { continue }
            let far = places[step[a]].step[b]
            if far >= 0, far == places[step[b]].step[a] { out.append((far, Float(2).squareRoot())) }
        }
        for r in rungs where r.low == i || r.high == i {
            let up = places[r.high].position.z - places[r.low].position.z
            out.append(r.low == i ? (r.high, max(1, (up / Limit.storey).rounded(.down))) : (r.low, 1))
        }
        return out
    }

    /// Find the places at both ends of every ladder. A ladder whose floor has gone leads nowhere.
    private func lean() {
        let old = rungs
        rungs = ladders.compactMap { l in
            func end(_ p: Point) -> Int? {
                let x = Int(((p.x - corner.x) / Self.tile).rounded(.down)), y = Int(((p.y - corner.y) / Self.tile).rounded(.down))
                guard x >= 0, x < wide, y >= 0, y < deep else { return nil }
                return nearest(p, in: columns[x * deep + y].filter { abs(places[$0].position.z - p.z) <= Limit.level })
            }
            guard let low = end(l.foot), let high = end(l.head), low != high else { return nil }
            let wall = Point(l.head.x - l.foot.x, l.head.y - l.foot.y, 0)
            return (low, high, l.foot + wall / 8)
        }
        for i in Set((old + rungs).flatMap { [$0.low, $0.high] }) { links[i] = ways(i) }
    }

    /// The line that someone follows along a route: up and down at the ladder, or at the edge of a drop.
    func path(_ route: [Int]) -> [Point] {
        guard let first = route.first else { return [] }
        return [places[first].position] + zip(route, route.dropFirst()).flatMap { a, b -> [Point] in
            let from = places[a].position, to = places[b].position
            if abs(to.z - from.z) <= Limit.level / 2 { return [to] }
            let at = rungs.first { ($0.low, $0.high) == (a, b) || ($0.low, $0.high) == (b, a) }?.at ?? (from + to) / 2
            return [Point(at.x, at.y, from.z), Point(at.x, at.y, to.z), to]
        }
    }

    /// Take a destroyed object away, and work out the ground around it again. Returns whether there was anything to take.
    @discardableResult func remove(_ object: Int) -> Bool {
        guard let box = solid.remove(object) else { return false }
        func tiles(_ low: Float, _ high: Float, _ origin: Float, _ count: Int) -> Range<Int> {
            let from = min(max(Int(((low - origin) / Self.tile).rounded(.down)), 0), count)
            return from..<max(from, min(Int(((high - origin) / Self.tile).rounded(.down)) + 1, count))
        }
        survey(tiles(box.low.x, box.high.x, corner.x, wide), tiles(box.low.y, box.high.y, corner.y, deep))
        return true
    }

    /// The place to land on when the floor at `i` has gone.
    func below(_ i: Int) -> Int? {
        let p = places[i].position, x = Int((p.x - corner.x) / Self.tile), y = Int((p.y - corner.y) / Self.tile)
        return columns[x * deep + y].filter { places[$0].position.z <= p.z + 1 }.max { places[$0].position.z < places[$1].position.z }
    }

    /// The nearest other place on the same floor that suits.
    func beside(_ i: Int, _ suits: (Int) -> Bool) -> Int? {
        let p = places[i].position
        return places.indices.filter { $0 != i && places[$0].open && abs(places[$0].position.z - p.z) < 48 && distance(i, $0) < 4 && suits($0) }
            .min { (distance(i, $0), $0) < (distance(i, $1), $1) }
    }

    /// Whether somebody can fall from one place to another without touching a wall, at the knees or the head.
    func drops(from i: Int, to j: Int) -> Bool {
        let a = places[i].position, b = places[j].position
        let way = (0...13).map { k -> Point in let t = Float(k) / 13;  // walls stand on the edges of tiles, and with 13 steps no step ends on one
            return Point(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t * t) }
        return [Float(24), 90].allSatisfy { h in zip(way, way.dropFirst()).allSatisfy { clear($0 + Point(0, 0, h), $1 + Point(0, 0, h)) } }
    }

    private func survey(_ xs: Range<Int>, _ ys: Range<Int>) {
        for x in xs { for y in ys {
            let old = columns[x * deep + y]
            var now: [Int] = []
            for p in floors(x, y) {
                if let same = old.first(where: { abs(places[$0].position.z - p.z) < 0.5 }) { now.append(same) } else {
                    now.append(places.count)
                    places.append(Place(position: p, step: [-1, -1, -1, -1], cover: [0, 0, 0, 0]))
                    links.append([])
                }
            }
            for i in old where !now.contains(i) { places[i] = Place(position: places[i].position, step: [-1, -1, -1, -1], cover: [0, 0, 0, 0], open: false); links[i] = [] }
            columns[x * deep + y] = now
        } }
        // What is beside a place reaches one tile further, and diagonal steps one more.
        func each(_ margin: Int, _ visit: (Int, Int, Int) -> Void) {
            for x in max(xs.lowerBound - margin, 0)..<min(xs.upperBound + margin, wide) {
                for y in max(ys.lowerBound - margin, 0)..<min(ys.upperBound + margin, deep) { columns[x * deep + y].forEach { visit($0, x, y) } }
            }
        }
        each(1, edges)
        each(2) { i, _, _ in links[i] = ways(i) }
        lean()
    }

    private func floors(_ x: Int, _ y: Int) -> [Point] {
        let at = corner + (SIMD2(Float(x), Float(y)) + 0.5) * Self.tile, hits = solid.heights(x: at.x, y: at.y)
        // Thin layers such as rugs and road paint sit on the floor: only the top one counts.
        return hits.indices.filter { k in
            hits[k].slope > 0.7 && hits[k].z > Limit.bottom && (k + 1 == hits.count || hits[k + 1].z - hits[k].z >= Limit.headroom)
        }.map { Point(at.x, at.y, hits[$0].z) }
    }

    private func edges(_ i: Int, _ x: Int, _ y: Int) {
        let p = places[i].position
        for side in 0..<4 {
            let over = Self.sides[side], low = p + Point(0, 0, Limit.low), high = p + Point(0, 0, Limit.high)
            let isLow = !solid.clear(low, low + over * Self.tile), isHigh = !solid.clear(high, high + over * Self.tile)
            places[i].cover[side] = isLow ? (isHigh ? 2 : 1) : 0
            places[i].step[side] = -1
            let (nx, ny) = (x + Int(over.x), y + Int(over.y))
            places[i].climb[side] = -1
            guard !isHigh, nx >= 0, nx < wide, ny >= 0, ny < deep else { continue }
            // The highest floor that is not too far up is the one underfoot there. It is a step, something to climb, or a drop.
            let near = columns[nx * deep + ny].map { (place: $0, rise: places[$0].position.z - p.z) }.filter { $0.rise <= Limit.level && $0.rise >= -Limit.drop }
            guard let next = near.max(by: { $0.rise < $1.rise }) else { continue }
            if !isLow, abs(next.rise) <= Limit.level { places[i].step[side] = next.place } else if !isLow || abs(next.rise) <= Limit.over || next.rise > 0 { places[i].climb[side] = next.place }
        }
    }

    func reach(from start: Int, limit: Float, blocked: Set<Int> = []) -> Reach {
        var out = Reach(), open = [(cost: Float(0), at: start)]  // a heap with the nearest place first
        out.cost[start] = 0
        func before(_ a: Int, _ b: Int) -> Bool { (open[a].cost, open[a].at) < (open[b].cost, open[b].at) }
        while let (base, i) = open.first {
            open.swapAt(0, open.count - 1)
            open.removeLast()
            var k = 0
            while true {
                var least = k
                for child in [2 * k + 1, 2 * k + 2] where child < open.count && before(child, least) { least = child }
                if least == k { break }
                open.swapAt(k, least)
                k = least
            }
            if base > out.cost[i]! { continue }  // a shorter way was found since
            for (j, c) in links[i] where base + c <= limit && !blocked.contains(j) && base + c < out.cost[j] ?? .infinity {
                out.cost[j] = base + c
                out.from[j] = i
                open.append((base + c, j))
                var k = open.count - 1
                while k > 0, before(k, (k - 1) / 2) { open.swapAt(k, (k - 1) / 2); k = (k - 1) / 2 }
            }
        }
        return out
    }

    func nearest(_ p: Point, in some: some Sequence<Int>) -> Int? {
        some.min { (length(places[$0].position - p), $0) < (length(places[$1].position - p), $1) }
    }

    func clear(_ a: Point, _ b: Point) -> Bool { solid.clear(a, b) }
    /// The object that a shot along this line strikes first, if any.
    func struck(_ a: Point, _ b: Point) -> (at: Float, object: Int)? { solid.struck(a, b, first: true) }
    func toughness(_ object: Int) -> Int { health.indices.contains(object) ? health[object] : 0 }
    func objects(near p: Point, within r: Float) -> Set<Int> { solid.objects(near: p, within: r) }
    /// The objects that give cover to someone at a place.
    func covering(_ i: Int) -> Set<Int> {
        let p = places[i].position
        return Set((0..<4).filter { places[i].cover[$0] > 0 }.compactMap { side in
            struck(p + Point(0, 0, Limit.low), p + Point(0, 0, Limit.low) + Self.sides[side] * Self.tile)?.object
        })
    }

    /// The tile of a place as the game counts it, 64 units high. Ground that lies a hair below a level belongs to that level.
    func tile(_ i: Int) -> Point { let p = places[i].position; return Point((p.x / 96).rounded(.down), (p.y / 96).rounded(.down), ((p.z + 1) / 64).rounded(.down)) }
    /// Whole tiles between two places, as the game counts them for shots.
    func tiles(_ a: Int, _ b: Int) -> Int { Int(length((tile(a) - tile(b)) * Point(96, 96, 64)) / Self.tile) }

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
