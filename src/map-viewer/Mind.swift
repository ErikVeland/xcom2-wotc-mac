// How the enemy decides. The decision trees and their weights come from the player's own copy of the game. This file runs them.
import Foundation

struct Minds: Decodable {
    struct Node: Decodable { let type: String, children, values: [String] }
    /// How much each thing counts when choosing where to go.
    struct Taste: Decodable { let cover, distance, flank, sight, fewInSight, friends, near, far: Float }
    struct Job: Decodable { let name: String, engaged: Bool, takers: [String] }
    let trees: [String: Node]   // by name, in small letters
    let tastes: [String: Taste]
    let jobs: [Job]             // in the order they are given out
}

enum Choice: Equatable { case move(Int), shoot(Int), watch, reload, mark(Int), patrol, skip }

/// Who has which job. A job goes to the first fitting unit, and stays there until it no longer fits.
struct Posts {
    private var held: [[Int]]  // for each job: one unit, or a whole group that has not met the squad

    init(slots: Int) { held = Array(repeating: [], count: slots) }

    func job(of e: Int, _ jobs: [Minds.Job]) -> String? { held.firstIndex { $0.contains(e) }.map { jobs[$0].name } }

    mutating func fill(_ b: Battle) {
        func fits(_ e: Int, _ k: Int) -> Bool {
            let u = b.units[e], job = b.minds.jobs[k], met = b.revealed[u.pod]
            guard u.alive, job.takers.contains(u.kind.template) else { return false }
            return met ? !job.engaged || u.alert == .fighting || u.alert == .wary && u.clues.contains { $0.sort != .guess } : !job.engaged && b.living(pod: u.pod).first == e
        }
        let enemies = b.living(.enemy)
        for k in held.indices {
            let later = enemies.filter { e in !held[...k].contains { $0.contains(e) } }
            if let first = held[k].first(where: { b.units[$0].alive }) { if fits(first, k) { continue } } else if !later.contains(where: { fits($0, k) }) { held[k] = []; continue }
            for j in k..<held.count { held[j] = [] }
            break
        }
        for k in held.indices where held[k].isEmpty {
            let free = enemies.filter { e in !held.contains { $0.contains(e) } }
            guard let e = b.minds.jobs[k].takers.lazy.compactMap({ t in free.first { b.units[$0].kind.template == t && fits($0, k) } }).first else { continue }
            held[k] = b.revealed[b.units[e].pod] ? [e] : b.living(pod: b.units[e].pod)
        }
    }
}

struct Mind {
    private let b: Battle, e: Int, mover: Side
    private(set) var unknown: Set<String> = []
    private var vars: [String: Int] = [:]  // kept for the unit's whole turn
    private var choice: Choice?, goal: Int?, dash = false
    private var ability = "", stack: [Int] = [], target = -1, score = 0, best: [String: (Int, Int)] = [:]
    private var clue = -1, clueScore = 0, bestClue = -1, bestClueScore = 0, clueCover = false, clueGoal: Int?
    private var watchers = 0

    init(_ battle: Battle, _ unit: Int, mover: Side = .enemy) { (b, e, self.mover) = (battle, unit, mover) }

    private var me: Unit { b.units[e] }
    private var soldiers: [Int] { b.living(.squad).filter { !b.units[$0].hidden } }
    /// Soldiers this enemy has seen and not forgotten.
    private var known: [Int] { soldiers.filter { s in me.clues.contains { $0.cause == .saw && $0.source == s } } }
    private var thought: Clue? { let k = clue >= 0 ? clue : bestClue; return me.clues.indices.contains(k) ? me.clues[k] : nil }

    mutating func decide(from root: String = "GenericAIRoot") -> Choice {
        (choice, goal, dash, ability, stack, target, best, clue, bestClue, clueGoal, clueCover) = (nil, nil, false, "", [], -1, [:], -1, -1, nil, false)
        _ = run(root)
        return choice ?? .skip
    }

    // MARK: The tree

    private mutating func run(_ name: String) -> Bool {
        let trees = b.minds.trees
        let own = name.hasPrefix("::") ? trees[((me.kind.mind ?? "") + name).lowercased()] : nil
        guard let node = own ?? trees[name.lowercased()] else { return act(name, []) }
        switch node.type {
        case "Selector": for c in node.children where run(c) { return true }; return false
        case "Sequence": for c in node.children where !run(c) { return false }; return true
        case "Inverter": return !run(node.children[0])
        case "Successor": _ = run(node.children[0]); return true
        case "RepeatUntilFail": for _ in 0..<128 where !run(node.children[0]) { return true }; return false
        case "RandFilter": return b.roll(100) < Int(node.values[0]) ?? 0 && run(node.children[0])
        case "RandSelector":  // tries its children in a random order, the heavier ones sooner
            var left = node.children.indices.map { ($0, $0 < node.values.count ? Int(node.values[$0]) ?? 1 : 1) }
            while !left.isEmpty {
                var k = b.roll(left.map(\.1).reduce(0, +)), pick = 0
                while k >= left[pick].1 { k -= left[pick].1; pick += 1 }
                if run(node.children[left.remove(at: pick).0]) { return true }
            }
            return false
        case "Condition": return test(name)
        case "StatCondition": return node.values.count > 2 && compare(stat(node.values), node.values[1], node.values[2])
        case "TargetStatCondition": return node.values.count > 2 && compare(health(), node.values[1], node.values[2])
        default: return act(name, node.values)
        }
    }

    private func compare(_ a: Float?, _ sign: String, _ text: String) -> Bool {
        guard let a, let b = Float(text.replacingOccurrences(of: "%", with: "")) else { return false }
        switch sign {
        case "<": return a < b
        case ">": return a > b
        case "<=": return a <= b
        case ">=": return a >= b
        case "==": return a == b
        default: return a != b
        }
    }

    private func split(_ name: String) -> (String, String) {
        let cut = name.split(separator: "-", maxSplits: 1).map(String.init)
        return (cut[0], cut.count > 1 ? cut[1] : "")
    }

    private func health() -> Float? { target >= 0 ? 100 * Float(b.units[target].health) / Float(b.units[target].kind.health) : nil }
    private func hit(_ t: Int) -> Int { b.odds(e, on: t).hit }

    private mutating func stat(_ values: [String]) -> Float? {
        switch values[0] {
        case "ActionPoints": return Float(me.actions)
        case "BTVar": return Float(vars[values.last!] ?? 0)
        case "SuppressorCount", "PriorityObjectAttackCount": return 0
        case "OverwatcherCount":
            let mates = values.count > 3 && values[3] == "1"
            return Float((mates ? b.living(.enemy).filter { $0 != e } : b.targets(e)).filter { b.units[$0].watching }.count)
        case "Difficulty": return Float(b.numbers.difficulty)
        case "eStat_AlertLevel": return Float(me.alert.rawValue)
        case "VisibleEnemyCount": return Float(b.targets(e).count)
        case "VisibleAllyCount": return Float(b.living(.enemy).filter { $0 != e && b.sees(e, $0) }.count)
        case "PlayerTurnCount": return Float(b.round)
        case "TopHitChance": return Float(b.targets(e).map(hit).max() ?? 0)
        case "AlertDataDistance": return thought.map { b.apart(me.at, $0.place) }
        case "AlertDataAge": return thought.map { Float(b.round - $0.turn) }
        case "AlertDataRadius": return 0
        default: unknown.insert(values[0]); return nil
        }
    }

    /// What a question is about that can never happen here: other missions, other enemies, other jobs' tools.
    private static let absent: Set<String> = [
        "HasHitAttackLimit", "AffectedByEffect", "IsUnitTypeVisible", "MultipleUnitsVisibleOfType", "IsTargetClosestOfType", "TargetTemplateNameIs", "TargetIsCivilian",
        "IsLastResortTarget", "HasNonLastResortEnemies", "TargetIsAlien", "TargetIsAdvent", "TargetIsChosen", "TargetIsEngagedChosen", "TargetIsAlly", "IsTargetTeam",
        "HasPriorityTargetUnit", "HasPriorityTargetObject", "AlertDataHasTag", "IsInDangerousArea", "HasTwoTurnAttackTargets", "HasEnemyVIP", "CanSeeLivingVIPOrCarriedVIP",
        "EvacWithinVisRange", "DarkEventActive", "ShouldMoveTowardGenericAbilityOption", "NumKilledCiviliansIsLessThanTurnCount", "ShouldPrioritizeTheLostTarget"]

    private mutating func test(_ name: String) -> Bool {
        let (head, tail) = split(name)
        switch head {
        case "IsAbilityAvailable", "IsAbilityReady":
            guard me.actions > 0 else { return false }
            switch tail {
            case "StandardMove": return true
            case "StandardShot": return me.ammo > 0 && !b.targets(e).isEmpty
            case "Overwatch": return me.ammo > 0
            case "Reload": return me.ammo < me.kind.clip
            case "MarkTarget": return !b.canMark(e).isEmpty
            default: return false
            }
        case "HasBTVar": return vars[tail] != nil
        case "IsFlanked": return b.targets(e).contains { b.field.shelter(at: me.at, from: b.units[$0].at).cover == 0 }
        case "HasValidTarget": return best[tail] != nil
        case "TargetHitChanceLow": return target >= 0 && hit(target) < 40
        case "TargetHitChanceHigh": return target >= 0 && hit(target) >= 80
        case "TargetIsKillable": return target >= 0 && hit(target) > 50 && me.kind.harm.least >= b.units[target].health
        case "IsFlankingTarget": return target >= 0 && b.field.shelter(at: b.units[target].at, from: me.at).cover == 0
        case "TargetIsEnemy": return target >= 0
        case "TargetAffectedByEffect": return tail == "MarkedTarget" && target >= 0 && b.units[target].marked > 0
        case "TargetHasHighestSoldierRank": return true  // they are all rookies
        case "TargetHasHighestTeamVisibility":
            func seen(_ t: Int) -> Int { b.living(.enemy).filter { b.sees($0, t) }.count }
            return target >= 0 && !b.targets(e).contains { seen($0) > seen(target) }
        case "IsTargetScamperInstigator": return target == b.culprit
        case "WasTargetPreviouslyConcealed": return b.uncovered.contains(target)
        case "IsActiveTeam": return (tail == "eTeam_XCom") == (mover == .squad)
        case "IsTeam": return tail == "eTeam_Alien"
        case "TemplateNameIs": return tail == me.kind.template
        case "HasAmmo": return me.ammo > 0
        case "HasRevealed": return b.revealed[me.pod]
        case "IsGroupLeader": return b.living(pod: me.pod).first == e
        case "IsMyJob": return b.job(e) == tail
        case "HasUnengagedJob": return b.minds.jobs.contains { $0.name == b.job(e) && !$0.engaged }
        case "IsOrangeAlert": return me.alert == .wary && me.clues.contains { $0.sort != .guess }
        case "HasValidAlertDataLocation": return bestClue >= 0
        case "AlertDataTileIsVisible": return thought.map { b.field.sees(me.at, $0.place, within: me.kind.sight / Battle.metres) } ?? false
        case "AlertDataIsAbsoluteKnowledge": return thought?.sort == .seen
        case "AlertDataWasEnemyThere": return thought?.sort == .lost
        case "AlertDataIsCorpseThere": return thought?.cause == .corpse
        case "AlertDataWasSoundMade": return false  // it asks for the noise's radius, which the game never fills in
        case "AlertDataIsAggressive": return thought?.provokes ?? false
        case "AlertDataIsType": return thought?.cause.rawValue == tail
        case "TargetIsNotAttackable": return thought.map { !b.units[$0.source].alive } ?? false
        default:
            if !Self.absent.contains(head) { unknown.insert(head) }
            return false
        }
    }

    private mutating func act(_ name: String, _ values: [String]) -> Bool {
        if values.first == "SetBTVar", values.count > 2 { vars[values[1]] = Int(values[2]); return true }
        if name.hasPrefix("AddToTargetScore_") { score += Int(name.dropFirst(17)) ?? 0; return true }
        if name.hasPrefix("AddToAlertDataScore_") { clueScore += Int(name.dropFirst(20)) ?? 0; return true }
        let (head, tail) = split(name)
        switch head {
        case "SelectAbility": choice = select(tail); return choice != nil
        case "SkipMove": choice = .skip; return true
        case "SelectGreenAlertAction": choice = .patrol; return true
        case "SetSuppressorStack": return true
        case "SetNextSuppressor": return false
        case "SetOverwatcherStack": watchers = b.targets(e).filter { b.units[$0].watching }.count; return true
        case "SetNextOverwatcher": watchers -= 1; return watchers >= 0
        // Choosing a target.
        case "SetTargetStack", "SetPotentialTargetStack", "SetVisiblePotentialTargetStack":
            ability = tail.isEmpty ? "Potential" : tail
            best[ability] = nil
            target = -1
            switch head {
            case "SetPotentialTargetStack": stack = known
            case "SetVisiblePotentialTargetStack": stack = b.targets(e)
            default: stack = tail == "StandardShot" ? b.targets(e) : tail == "MarkTarget" ? b.canMark(e) : []
            }
            return !stack.isEmpty
        case "SetNextTarget":
            guard !stack.isEmpty else { return false }
            (target, score) = (stack.removeFirst(), 0)
            return true
        case "UpdateBestTarget":
            if score > 0, score > best[ability]?.1 ?? 0 { best[ability] = (target, score) }
            return true
        case "TargetScoreByScaledMaxStat", "TargetScoreByScaledCurrStat":
            guard target >= 0, tail == "eStat_HP", let scale = values.first.flatMap(Float.init) else { return false }
            score += Int(Float(head.contains("Max") ? b.units[target].kind.health : b.units[target].health) * scale)
            return true
        // Choosing what to look into.
        case "SetAlertDataStack":
            b.forgetOld(e)
            (clue, clueScore, bestClue, bestClueScore) = (-1, 0, -1, 0)
            return !me.clues.isEmpty
        case "SetNextAlertData":
            guard clue + 1 < me.clues.count else { clue = -1; return false }
            clue += 1; clueScore = 0
            return true
        case "UpdateBestAlertData":
            if clueScore > bestClueScore { (bestClue, bestClueScore) = (clue, clueScore) }
            return true
        case "DeleteCurrentAlertData":
            let k = clue >= 0 ? clue : bestClue
            guard me.clues.indices.contains(k) else { return false }
            b.forget(e, k)
            if clue >= 0 { clue -= 1 } else { bestClue = -1 }
            return true
        // Choosing where to go.
        case "ResetDestinationSearch": goal = nil; return true
        case "UseDashMovement": dash = true; return true
        case "AlertDataMovementUseCover": clueCover = true; return true
        case "AlertDataMovementIgnoreCover": clueCover = false; return true
        case "FindDestinationWithLoS", "FindDestination": goal = place(tail, insight: head.hasSuffix("LoS")); return goal != nil
        case "FindAlertDataMovementDestination": goal = thought.flatMap { toward($0.place, cover: clueCover, strict: true) }; return goal != nil
        case "HeatSeekNearestUnconcealed":
            guard let t = known.min(by: { b.field.distance(me.at, b.units[$0].at) < b.field.distance(me.at, b.units[$1].at) }) else { return false }
            goal = toward(b.units[t].at, cover: true, strict: false)
            return goal != nil
        default: unknown.insert(head); return false
        }
    }

    private func select(_ ability: String) -> Choice? {
        switch ability {
        case "StandardMove": return goal.map { .move($0) }
        case "StandardShot": return best[ability].map { .shoot($0.0) }
        case "MarkTarget": return best[ability].map { .mark($0.0) }
        case "Overwatch": return .watch
        case "Reload": return .reload
        default: return nil
        }
    }

    // MARK: Where to go

    /// The closest place on the way, and by choice one in cover from everyone it knows of.
    private mutating func toward(_ place: Int, cover: Bool, strict: Bool) -> Int? {
        let way = b.reach(e, moves: dash ? nil : 1), places = way.cost.keys.sorted()
        func near(_ p: Int) -> Float { b.field.distance(p, place) }
        guard var goal = places.min(by: { near($0) < near($1) }) else { return nil }
        if cover, !(strict && known.isEmpty) {
            let threats = known.map { b.units[$0].at }, aim = goal
            let safe = places.filter { p in
                b.field.places[p].cover.contains { $0 > 0 } && threats.allSatisfy { b.field.shelter(at: p, from: $0).cover > 0 || !b.field.sees(p, $0, within: me.kind.sight / Battle.metres) }
            }
            if let found = safe.min(by: { b.field.distance($0, aim) < b.field.distance($1, aim) }) { goal = found } else if strict { return nil }
        }
        return goal == me.at ? nil : goal
    }

    private struct Worth { var cover: Float = 0, range: Float = 0, near = false, flank: Float = 0, sight: Float = -1, few: Float = -1, friends: Float = 0, spread: Float = 1 }

    /// What a place offers, before anyone's taste comes into it.
    private func worth(_ p: Int, _ known: [Int], _ mates: [Int]) -> Worth {
        let n = b.numbers, tiles = me.kind.sight / Battle.metres, leads = b.living(pod: me.pod).first == e
        func value(_ cover: Int) -> Float { [n.noCover, n.midCover, leads ? n.leaderCover : n.goodCover][cover] }
        var out = Worth()
        let seen = known.filter { b.field.sees(p, b.units[$0].at, within: tiles) }
        let friends = mates.filter { b.field.sees(p, b.units[$0].at, within: tiles) }
        let sides = seen.isEmpty ? b.field.places[p].cover.filter { $0 > 0 } : seen.map { b.field.shelter(at: p, from: b.units[$0].at).cover }
        if !sides.isEmpty { out.cover = sides.map(value).reduce(0, +) / Float(sides.count) }
        if let far = (seen.isEmpty ? known : seen).map({ b.apart(p, b.units[$0].at) }).min() {
            out.near = far <= me.kind.ideal
            out.range = 1 - abs(far - me.kind.ideal) / n.distanceScale
        }
        if seen.contains(where: { b.field.shelter(at: b.units[$0].at, from: p).cover == 0 }) { out.flank = 1 }
        if !seen.isEmpty {
            out.sight = 0.25 * Float(seen.count)
            out.few = seen.count > 4 ? 0.1 : 1 - 0.25 * Float(seen.count - 1)
        }
        if !friends.isEmpty { out.friends = friends.count > 4 ? 1 : 1 - 1 / Float(1 << friends.count) }
        // Keeping apart: a place beside a friend, a soldier or the one being left counts for less.
        let close = ((seen + friends).map { b.units[$0].at } + [me.at]).map { b.apart(p, $0) }.min()!
        if close < n.spread {
            let step = (0..<4).first { close <= (Float($0) + 1.415) * Battle.metres } ?? 4
            out.spread = n.spreadLeast + (1 - n.spreadLeast) * Float(step) / 4
        }
        return out
    }

    /// The place that gains most over staying put, or nil when nowhere is better.
    private mutating func place(_ taste: String, insight: Bool) -> Int? {
        guard let t = b.minds.tastes[taste.lowercased()] else { unknown.insert(taste); return nil }
        let way = b.reach(e, moves: 1), known = known, mates = b.living(.enemy).filter { $0 != e }
        var here = worth(me.at, known, mates)
        if here.range > 0 { here.range *= b.numbers.linger }
        func range(_ w: Worth) -> Float { w.range * (w.near ? t.near : t.far) }
        var top: (Int, Float)?
        let places = way.cost.keys.sorted().filter { p in p != me.at && (t.cover == 0 || b.field.places[p].cover.contains { $0 > 0 }) }
        var worths = [Worth](repeating: Worth(), count: places.count)
        worths.withUnsafeMutableBufferPointer { out in  // lines of sight take the time, so every core helps
            let (mind, out) = (self, out)
            DispatchQueue.concurrentPerform(iterations: places.count) { out[$0] = mind.worth(places[$0], known, mates) }
        }
        for (p, w) in zip(places, worths) {
            if insight, w.sight < 0 { continue }
            var total = (w.cover - here.cover) * t.cover + (range(w) - range(here)) * t.distance + (w.flank - here.flank) * t.flank
            total += (w.sight - here.sight) * t.sight + (w.few - here.few) * t.fewInSight + (w.friends - here.friends) * t.friends
            if total > 0 { total *= w.spread }
            if total > top?.1 ?? 0 { top = (p, total) }
        }
        return top?.0
    }
}
