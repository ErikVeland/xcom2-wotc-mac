// What the panels around the picture say. Hud.swift draws it.
import Foundation

struct Screen: Equatable {
    struct Button: Equatable { let key, name, symbol: String, ready: Bool, chosen: Bool }
    struct Soldier: Equatable { let name: String, health, most, ammo, clip, actions, will, calm: Int, notes: [String] }
    struct Shot: Equatable { let target: String, health, most: Int, odds: Odds, damage: ClosedRange<Int>, why: [Reason] }
    struct Enemy: Equatable { let unit: Int, name: String, open, inReach, chosen: Bool }  // `open` means without cover from here
    struct Goal: Equatable { let text: String, done: Bool }

    var title = "", goals: [Goal] = [], soldier: Soldier?, shot: Shot?, buttons: [Button] = [], enemies: [Enemy] = [], message = ""
}

extension Stage {
    func screen() -> Screen {
        let b = battle, u = b.units[chosen], over = b.winner != nil
        var out = Screen(message: message)
        out.title = over ? (b.winner == .squad ? "Mission complete" : "Mission failed") : "Turn \(side == .enemy && b.turn == .squad ? b.round - 1 : b.round)  \u{00B7}  \(side == .squad ? "Your squad" : "Enemy")"
        if let c = b.charge { out.goals.append(.init(text: "Plant the charge on the statue", done: c.planted)) }
        out.goals.append(.init(text: "Defeat every enemy", done: b.living(.enemy).isEmpty))
        guard !over else { return out }

        var notes = b.units.filter { $0.bleeding > 0 }.map { "\($0.kind.name) bleeds out in \($0.bleeding) turn\($0.bleeding == 1 ? "" : "s")" }
        if u.hidden { notes.insert("Hidden", at: 0) }
        if u.marked > 0 { notes.insert("Marked", at: 0) }
        out.soldier = .init(name: u.kind.name, health: health[chosen], most: u.kind.health, ammo: u.ammo, clip: u.kind.clip, actions: side == .squad ? u.actions : 0, will: u.will, calm: u.calm, notes: notes)

        let targets = b.targets(chosen), able = mine && u.actions > 0, sheltered = field.places[u.at].cover.contains { $0 > 0 }
        out.buttons = [
            .init(key: "1", name: aimed == nil ? "Aim" : "Fire", symbol: "scope", ready: able && u.ammo > 0 && !targets.isEmpty, chosen: aimed != nil),
            .init(key: "2", name: "Overwatch", symbol: "eye", ready: able && u.ammo > 0, chosen: false),
            .init(key: "3", name: "Reload", symbol: "arrow.clockwise", ready: able && u.ammo < u.kind.clip, chosen: false),
            .init(key: "4", name: "Hunker down", symbol: "shield", ready: able && sheltered, chosen: false),
            .init(key: "5", name: "Grenade", symbol: "burst", ready: able && u.grenades > 0, chosen: !lobs.isEmpty),
            .init(key: "6", name: "Plant charge", symbol: "timer", ready: mine && b.canPlant(chosen), chosen: false),
            .init(key: "\r", name: "End turn", symbol: "forward.end", ready: mine, chosen: false)]
        // Enemies on screen, which are the ones the squad sees.
        out.enemies = b.living(.enemy).filter { seen[$0] }.map { e in
            .init(unit: e, name: b.units[e].kind.name, open: b.field.shelter(at: b.units[e].at, from: u.at).cover == 0, inReach: targets.contains(e), chosen: aimed == e)
        }
        if let aimed {
            var why: [Reason] = []
            let odds = b.odds(chosen, on: aimed) { why.append($0) }, t = b.units[aimed], harm = u.kind.harm
            out.shot = .init(target: t.kind.name, health: health[aimed], most: t.kind.health, odds: odds, damage: harm.least...(harm.damage + harm.spread + (harm.plusOne > 0 ? 1 : 0)), why: why)
        }
        return out
    }
}
