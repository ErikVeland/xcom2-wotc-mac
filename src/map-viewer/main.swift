// Draws one Gatecrasher map with Metal 4.
// Run it without arguments for the options.
import AppKit
import Metal
import QuartzCore
import simd
import UniformTypeIdentifiers

func stop(_ text: String) -> Never { FileHandle.standardError.write(Data((text + "\n").utf8)); exit(1) }

struct Pack: Decodable {
    struct Texture: Decodable { let name, format: String; let srgb: Bool; let mips: [[Int]] }
    struct Material: Decodable {
        let family: Int, flags: UInt32, cut, blended: Bool
        let colour, normal: [Int], masks, extra: Int  // texture numbers, or one of the built-in ones below zero
        let tint, glow, reflect, metal, tile, sharp: [Float], rough: Float
    }
    let vertices, indices, instances, area, paint, triangles: [Int]
    struct Thing: Decodable { let name: String, health: Int }
    let objects: [Thing]
    let ladders: [[Float]]  // the foot of each, and the spot it leads to
    let sounds: [String: [[Int]]]
    let figures: [Int]  // where the corners and indices of all soldiers are, and the number of indices
    let rules: Stage.Script
    let textures: [Texture]
    let materials: [Material]
    let draws: [[Int]]
}

// These match the structs in Shaders.metal.
struct Instance { var row0, row1, row2, row3: SIMD4<Float>; var material, paint, painted, object: UInt32 }
struct Material {
    var colour, normal: (MTLResourceID, MTLResourceID, MTLResourceID), masks, extra: MTLResourceID
    var tint, glow, reflect, metal: SIMD4<Float>
    var tile, sharp: SIMD2<Float>
    var rough: Float, flags: UInt32, pad: SIMD2<Float> = .zero
}
struct Frame { var view, sun, crowd: simd_float4x4; var eye, sunDirection: SIMD4<Float> }
struct Group { let range: Range<Int>; let cut, blended: Bool; let pipeline: MTLRenderPipelineState }  // draws that share a pipeline

struct Camera {
    var target = SIMD3<Float>(700, 200, 100), turn: Float = 0.75, tilt: Float = 0.75, distance: Float = 3600, cut: Float = 1e6, spread: Float = tan(.pi * 25 / 180)  // half the height of the view, one unit away

    var eye: SIMD3<Float> { target - forward * distance }
    var forward: SIMD3<Float> { SIMD3(cos(turn) * cos(tilt), sin(turn) * cos(tilt), -sin(tilt)) }
    var right: SIMD3<Float> { SIMD3(-sin(turn), cos(turn), 0) }  // the engine's axes are left handed

    static func look(_ eye: SIMD3<Float>, _ f: SIMD3<Float>, _ r: SIMD3<Float>) -> simd_float4x4 {
        let u = cross(f, r)
        return simd_float4x4(rows: [SIMD4(r, -dot(r, eye)), SIMD4(u, -dot(u, eye)), SIMD4(f, -dot(f, eye)), SIMD4(0, 0, 0, 1)])
    }

    mutating func show(_ v: View, aspect: Float) {
        (turn, tilt, distance) = (atan2(v.ahead.y, v.ahead.x), -asin(min(max(v.ahead.z, -1), 1)), 100)
        target = v.eye + v.ahead * distance
        spread = tan(v.spread * .pi / 360) / aspect
    }

    /// Direction through a point on screen, where both axes run from -1 to 1.
    func ray(_ p: SIMD2<Float>, aspect: Float) -> SIMD3<Float> {
        simd_normalize(forward + right * p.x * aspect * spread + cross(forward, right) * p.y * spread)
    }

    func projection(_ aspect: Float) -> simd_float4x4 {
        let near: Float = 16, far: Float = 60000, s = 1 / spread
        let p = simd_float4x4(rows: [SIMD4(s / aspect, 0, 0, 0), SIMD4(0, s, 0, 0),
                                     SIMD4(0, 0, far / (far - near), -near * far / (far - near)), SIMD4(0, 0, 1, 0)])
        return p * Camera.look(eye, forward, right)
    }
}

extension SIMD4<Float> { var xyz: SIMD3<Float> { SIMD3(x, y, z) } }

final class Renderer {
    static let colour = MTLPixelFormat.bgra8Unorm, samples = 4, ahead = 3, markLimit = 16384, figureLimit = 16, boneBytes = 256 * 48
    let device: MTLDevice, queue: MTL4CommandQueue, residency: MTLResidencySet, table: MTL4ArgumentTable
    let allocators: [MTL4CommandAllocator], command: MTL4CommandBuffer, done: MTLSharedEvent
    let marks, shadow, shadowCutout: MTLRenderPipelineState
    let write, read: MTLDepthStencilState
    let indices, uniforms, shown, markBuffer: MTLBuffer
    let shadows, crowdShadows: MTLTexture
    let figureIndices, bones, storedBones: MTLBuffer  // the stored ones hold every frame of every clip
    let figureShadow, figureShadowCutout: MTLRenderPipelineState, figureDraws: [[(draw: [Int], cut: Bool, pipeline: MTLRenderPipelineState)]], boneStart: [Int]
    let draws: [[Int]], groups: [Group], indexBytes: Int
    let spheres: [SIMD4<Float>], field: Field, rules: Stage.Script, speaker: Speaker?
    let sunDirection = simd_normalize(SIMD3<Float>(-0.45, -0.35, 0.82))
    static let sunTurn: Float = atan2(0.35, 0.45)  // a camera turned this way has the sun behind it
    var targets: (colour: MTLTexture, depth: MTLTexture)?
    var frame: UInt64 = 0, shadowCut: Float = .nan
    private static let reach: Float = 5600  // half the side of the square that the sun's view covers
    private(set) var gpuMilliseconds: [Double] = []
    private let lock = NSLock()
    private var keep: [MTLAllocation] = []
    private let placed: UnsafeMutablePointer<Instance>, placedAt: [Int: [Int]]  // everything drawn in the map, and where each object is in it
    var veiled: Set<Int> = []  // objects left out because they hide a soldier; their shadows stay
    private var hidden: Set<Int> = [], stored: [Int: (SIMD4<Float>, SIMD4<Float>, SIMD4<Float>, SIMD4<Float>)] = [:]

    init(pack url: URL, shaders: URL) throws {
        guard let device = MTLCreateSystemDefaultDevice(), device.supportsFamily(.metal4),
              let queue = device.makeMTL4CommandQueue(), let command = device.makeCommandBuffer(),
              let done = device.makeSharedEvent() else { stop("This Mac does not support Metal 4.") }
        (self.device, self.queue, self.command, self.done) = (device, queue, command, done)
        allocators = (0..<Self.ahead).map { _ in device.makeCommandAllocator()! }
        residency = try device.makeResidencySet(descriptor: MTLResidencySetDescriptor())

        let data = try Data(contentsOf: url, options: .alwaysMapped)
        func number(_ at: Int) -> Int { data.withUnsafeBytes { Int($0.loadUnaligned(fromByteOffset: at, as: UInt64.self)) } }
        guard data.count > 24, data.prefix(7) == Data("GCPACK5".utf8) else { stop("Not a map pack from this version of pack.py.") }
        let pack = try JSONDecoder().decode(Pack.self, from: data.subdata(in: number(8)..<number(8) + number(16)))

        func buffer(_ offset: Int, _ length: Int) -> MTLBuffer {
            data.withUnsafeBytes { device.makeBuffer(bytes: $0.baseAddress! + offset, length: length, options: .storageModeShared)! }
        }
        let vertices = buffer(pack.vertices[0], pack.vertices[1] * 32)
        indexBytes = pack.indices[1] * 4
        indices = buffer(pack.indices[0], indexBytes)

        let textures = try pack.textures.map { t -> MTLTexture in
            let formats: [String: (MTLPixelFormat, MTLPixelFormat, Int)] = [
                "PF_DXT1": (.bc1_rgba, .bc1_rgba_srgb, 8), "PF_DXT3": (.bc2_rgba, .bc2_rgba_srgb, 16),
                "PF_BC4": (.bc4_rUnorm, .bc4_rUnorm, 8), "PF_A8R8G8B8": (.bgra8Unorm, .bgra8Unorm_srgb, 4),
                "PF_DXT5": (.bc3_rgba, .bc3_rgba_srgb, 16), "PF_BC5": (.bc5_rgUnorm, .bc5_rgUnorm, 16)]
            guard let (linear, srgb, block) = formats[t.format] else { throw CocoaError(.fileReadCorruptFile) }
            let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: t.srgb ? srgb : linear, width: t.mips[0][0], height: t.mips[0][1], mipmapped: false)
            d.mipmapLevelCount = t.mips.count
            d.storageMode = .shared
            let texture = device.makeTexture(descriptor: d)!
            data.withUnsafeBytes { raw in
                for (level, m) in t.mips.enumerated() {
                    texture.replace(region: MTLRegionMake2D(0, 0, m[0], m[1]), mipmapLevel: level,
                                    withBytes: raw.baseAddress! + m[2], bytesPerRow: (t.format == "PF_A8R8G8B8" ? m[0] : (m[0] + 3) / 4) * block)
                }
            }
            return texture
        }

        // Stand-ins for textures that a material does not use: white, a flat normal, and masks that change nothing.
        let plain = [[255, 255, 255, 255], [128, 128, 255, 255], [255, 255, 255, 0]].map { (c: [UInt8]) -> MTLTexture in
            let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .rgba8Unorm, width: 1, height: 1, mipmapped: false)
            d.storageMode = .shared
            let t = device.makeTexture(descriptor: d)!
            t.replace(region: MTLRegionMake2D(0, 0, 1, 1), mipmapLevel: 0, withBytes: c, bytesPerRow: 4)
            return t
        }
        func id(_ i: Int) -> MTLResourceID { (i < 0 ? plain[-i - 1] : textures[i]).gpuResourceID }
        func four(_ v: [Float]) -> SIMD4<Float> { SIMD4(v[0], v[1], v[2], v.count > 3 ? v[3] : 0) }
        let materials = pack.materials.map { m in
            Material(colour: (id(m.colour[0]), id(m.colour[1]), id(m.colour[2])), normal: (id(m.normal[0]), id(m.normal[1]), id(m.normal[2])),
                     masks: id(m.masks), extra: id(m.extra), tint: four(m.tint), glow: four(m.glow), reflect: four(m.reflect), metal: four(m.metal),
                     tile: SIMD2(m.tile[0], m.tile[1]), sharp: SIMD2(m.sharp[0], m.sharp[1]), rough: m.rough, flags: m.flags)
        }
        let instances = buffer(pack.instances[0], pack.instances[1] * MemoryLayout<Instance>.stride)
        let paint = buffer(pack.paint[0], max(pack.paint[1], 1) * 4)
        // Solid draws come first, then cutouts, then blended ones, with each material family together.
        func order(_ d: [Int]) -> Int { let m = pack.materials[d[0]]; return (m.blended ? 200 : m.cut ? 100 : 0) + m.family }
        let sorted = pack.draws.sorted { (order($0), $0[0]) < (order($1), $1[0]) }
        draws = sorted

        // A sphere around every drawn object, so objects outside the view can be skipped.
        let corners = vertices.contents(), corner = indices.contents().bindMemory(to: UInt32.self, capacity: pack.indices[1])
        var spheres = [SIMD4<Float>](repeating: .zero, count: pack.instances[1])
        let placed = instances.contents().bindMemory(to: Instance.self, capacity: pack.instances[1])
        for d in draws {
            var low = SIMD3<Float>(repeating: .infinity), high = -low
            for i in d[1]..<d[1] + d[2] {
                let p = corners.loadUnaligned(fromByteOffset: (d[3] + Int(corner[i])) * 32, as: (Float, Float, Float).self)
                low = simd_min(low, SIMD3(p.0, p.1, p.2)); high = simd_max(high, SIMD3(p.0, p.1, p.2))
            }
            let middle = (low + high) / 2, radius = simd_length(high - low) / 2
            for i in d[4]..<d[4] + d[5] {
                let m = placed[i], stretch = [m.row0, m.row1, m.row2].map { simd_length($0.xyz) }.max()!
                spheres[i] = SIMD4(m.row0.xyz * middle.x + m.row1.xyz * middle.y + m.row2.xyz * middle.z + m.row3.xyz, radius * stretch)
            }
        }
        (self.spheres, self.placed) = (spheres, placed)
        placedAt = Dictionary(grouping: 0..<pack.instances[1]) { Int(placed[$0].object) }
        shown = device.makeBuffer(length: (Self.ahead + 1) * spheres.count * 4, options: .storageModeShared)!
        let all = shown.contents().bindMemory(to: UInt32.self, capacity: spheres.count)
        for i in 0..<spheres.count { all[i] = UInt32(i) }  // the first part lists everything, for shadows
        markBuffer = device.makeBuffer(length: Self.ahead * Self.markLimit * MemoryLayout<Mark>.stride, options: .storageModeShared)!
        let (triangles, owner) = data.withUnsafeBytes { raw in
            ((0..<pack.triangles[2] * 3).map { i in
                let p = raw.loadUnaligned(fromByteOffset: pack.triangles[0] + i * 12, as: (Float, Float, Float).self)
                return Point(p.0, p.1, p.2)
            }, (0..<pack.triangles[2]).map { raw.loadUnaligned(fromByteOffset: pack.triangles[1] + $0 * 4, as: Int32.self) })
        }
        field = Field(triangles: triangles, owner: owner, health: pack.objects.map(\.health),
                      ladders: pack.ladders.map { Ladder(foot: Point($0[0], $0[1], $0[2]), head: Point($0[3], $0[4], $0[5])) },
                      corner: SIMD2(Float(pack.area[0]), Float(pack.area[1])), wide: pack.area[2], deep: pack.area[3])
        rules = pack.rules
        speaker = Speaker(pack.sounds, in: data)
        let figureVertices = buffer(pack.figures[0], pack.figures[1] - pack.figures[0])
        figureIndices = buffer(pack.figures[1], pack.figures[2] * 4)
        bones = device.makeBuffer(length: Self.ahead * Self.figureLimit * Self.boneBytes, options: .storageModeShared)!
        var start = 0
        boneStart = rules.looks.map { look in defer { start += look.bones[1] * look.bones[2] * 3 }; return start }
        let stored = device.makeBuffer(length: start * 16, options: .storageModeShared)!
        storedBones = stored
        for (look, at) in zip(rules.looks, boneStart) {
            data.withUnsafeBytes { (stored.contents() + at * 16).copyMemory(from: $0.baseAddress! + look.bones[0], byteCount: look.bones[1] * look.bones[2] * 48) }
        }
        let materialBuffer = device.makeBuffer(bytes: materials, length: materials.count * MemoryLayout<Material>.stride, options: .storageModeShared)!
        uniforms = device.makeBuffer(length: Self.ahead * 1024, options: .storageModeShared)!

        let sd = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .depth32Float, width: 4096, height: 4096, mipmapped: false)
        sd.usage = [.renderTarget, .shaderRead]; sd.storageMode = .private
        shadows = device.makeTexture(descriptor: sd)!
        (sd.width, sd.height) = (2048, 2048)
        crowdShadows = device.makeTexture(descriptor: sd)!

        let library = try device.makeLibrary(source: String(contentsOf: shaders, encoding: .utf8), options: nil)
        let compiler = try device.makeCompiler(descriptor: MTL4CompilerDescriptor())
        func pipeline(_ fragment: String?, vertex: String = "surface_vertex", family: Int = 0, cut: Bool = false, colour: Bool = true, blend: Bool = false) throws -> MTLRenderPipelineState {
            func function(_ name: String) -> MTL4FunctionDescriptor {
                let f = MTL4LibraryFunctionDescriptor(); f.library = library; f.name = name
                guard name == "surface_fragment" else { return f }
                let constants = MTLFunctionConstantValues()
                var (family, cut) = (UInt32(family), cut)
                constants.setConstantValue(&family, type: .uint, index: 0)
                constants.setConstantValue(&cut, type: .bool, index: 1)
                let s = MTL4SpecializedFunctionDescriptor(); s.functionDescriptor = f; s.constantValues = constants
                return s
            }
            let d = MTL4RenderPipelineDescriptor()
            d.vertexFunctionDescriptor = function(vertex)
            if let fragment { d.fragmentFunctionDescriptor = function(fragment) }
            d.rasterSampleCount = colour ? Self.samples : 1
            if colour {
                let c = d.colorAttachments[0]!
                c.pixelFormat = Self.colour
                if blend {
                    c.blendingState = .enabled
                    c.sourceRGBBlendFactor = .one; c.destinationRGBBlendFactor = .oneMinusSourceAlpha
                    c.sourceAlphaBlendFactor = .zero; c.destinationAlphaBlendFactor = .one
                }
            }
            return try compiler.makeRenderPipelineState(descriptor: d)
        }
        groups = try Dictionary(grouping: sorted.indices, by: { order(sorted[$0]) }).sorted { $0.key < $1.key }.map { _, at in
            let m = pack.materials[sorted[at[0]][0]]
            return Group(range: at.first!..<at.last! + 1, cut: m.cut, blended: m.blended,
                         pipeline: try pipeline("surface_fragment", family: m.family, cut: m.cut, blend: m.blended))
        }
        marks = try pipeline("mark_fragment", vertex: "mark_vertex", blend: true)
        shadow = try pipeline(nil, colour: false)
        shadowCutout = try pipeline("shadow_cutout", colour: false)
        figureShadow = try pipeline(nil, vertex: "figure_vertex", colour: false)
        figureShadowCutout = try pipeline("shadow_cutout", vertex: "figure_vertex", colour: false)
        var made: [Int: MTLRenderPipelineState] = [:]
        figureDraws = try rules.looks.map { look in
            try look.draws.sorted { order($0) < order($1) }.map { d in
                let m = pack.materials[d[0]]
                if made[order(d)] == nil { made[order(d)] = try pipeline("surface_fragment", vertex: "figure_vertex", family: m.family, cut: m.cut) }
                return (d, m.cut, made[order(d)]!)
            }
        }
        func depth(_ write: Bool) -> MTLDepthStencilState {
            let d = MTLDepthStencilDescriptor(); d.depthCompareFunction = .lessEqual; d.isDepthWriteEnabled = write
            return device.makeDepthStencilState(descriptor: d)!
        }
        (write, read) = (depth(true), depth(false))

        let td = MTL4ArgumentTableDescriptor(); td.maxBufferBindCount = 10; td.maxTextureBindCount = 2
        table = try device.makeArgumentTable(descriptor: td)
        table.setAddress(vertices.gpuAddress, index: 0)
        table.setAddress(instances.gpuAddress, index: 1)
        table.setAddress(materialBuffer.gpuAddress, index: 2)
        table.setAddress(paint.gpuAddress, index: 7)
        table.setAddress(figureVertices.gpuAddress, index: 8)
        table.setTexture(shadows.gpuResourceID, index: 0)
        table.setTexture(crowdShadows.gpuResourceID, index: 1)

        keep = [vertices, indices, instances, materialBuffer, paint, uniforms, shown, markBuffer, shadows, crowdShadows, figureVertices, figureIndices, bones] + textures + plain
        residency.addAllocations(keep)
        residency.commit()
        residency.requestResidency()
        queue.addResidencySet(residency)
    }

    private func attachments(_ w: Int, _ h: Int) -> (colour: MTLTexture, depth: MTLTexture) {
        if let t = targets, t.colour.width == w, t.colour.height == h { return t }
        if frame > 1 { done.wait(untilSignaledValue: frame - 1, timeoutMS: 5000) }  // this frame is counted but not yet sent
        func make(_ format: MTLPixelFormat) -> MTLTexture {
            let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: format, width: w, height: h, mipmapped: false)
            d.textureType = .type2DMultisample; d.sampleCount = Self.samples; d.usage = .renderTarget; d.storageMode = .memoryless
            return device.makeTexture(descriptor: d)!
        }
        let t = (colour: make(Self.colour), depth: make(.depth32Float))
        targets = t
        return t
    }

    /// List the objects in view for this frame. Returns each draw's first entry and count.
    private func cull(_ view: simd_float4x4, eye: SIMD3<Float>, cut: Float, slot: Int) -> [(Int, Int)] {
        let start = (slot + 1) * spheres.count
        let list = shown.contents().bindMemory(to: UInt32.self, capacity: shown.length / 4)
        let r = view.transpose  // its columns are the rows of the matrix
        let planes = [r[3] + r[0], r[3] - r[0], r[3] + r[1], r[3] - r[1], r[2]].map { $0 / simd_length($0.xyz) }
        var next = start
        return draws.map { d in
            let first = next
            for i in d[4]..<d[4] + d[5] {
                let s = spheres[i], p = SIMD4(s.xyz, 1)
                if !veiled.isEmpty, veiled.contains(Int(placed[i].object)) { continue }
                if s.z - s.w > cut || s.w < simd_distance(s.xyz, eye) * 0.0012 { continue }
                if planes.allSatisfy({ simd_dot($0, p) > -s.w }) { list[next] = UInt32(i); next += 1 }
            }
            return (first, next - first)
        }
    }

    /// Leave destroyed objects out of the picture, and bring back the ones that are whole again in a new battle.
    func hide(_ broken: Set<Int>) {
        guard broken != hidden else { return }
        for object in broken.symmetricDifference(hidden) {
            for i in placedAt[object] ?? [] {
                let old = placed[i]
                (placed[i].row0, placed[i].row1, placed[i].row2, placed[i].row3) = stored[i] ?? (.zero, .zero, .zero, .zero)  // no size, so nothing is drawn
                stored[i] = stored[i] == nil ? (old.row0, old.row1, old.row2, old.row3) : nil
            }
        }
        (hidden, shadowCut) = (broken, .nan)
    }

    private func draw(_ e: MTL4RenderCommandEncoder, _ range: Range<Int>, _ lists: [(Int, Int)]? = nil) {
        for i in range {
            let d = draws[i], (first, count) = lists?[i] ?? (d[4], d[5])
            if count == 0 { continue }
            e.drawIndexedPrimitives(primitiveType: .triangle, indexCount: d[2], indexType: .uint32,
                                    indexBuffer: indices.gpuAddress + UInt64(d[1] * 4), indexBufferLength: indexBytes - d[1] * 4,
                                    instanceCount: count, baseVertex: d[3], baseInstance: first)
        }
    }

    /// Write the bones of the soldiers near the view, and return them with a sun view that just holds them all.
    private func pose(_ figures: [Figure], view: simd_float4x4, sun: simd_float4x4, slot: Int) -> (looks: [Int], crowd: simd_float4x4, dot: Float) {
        let r = view.transpose, planes = [r[3] + r[0], r[3] - r[0], r[3] + r[1], r[3] - r[1], r[2]].map { $0 / simd_length($0.xyz) }
        // A shadow can fall into view from a little way outside.
        let near = figures.filter { f in planes.allSatisfy { simd_dot($0, SIMD4(f.at + Point(0, 0, 60), 1)) > -400 } }.prefix(Self.figureLimit).sorted { $0.look < $1.look }
        guard !near.isEmpty else { return ([], sun, 0) }
        var low = SIMD2<Float>(repeating: .infinity), high = -low
        for (i, f) in near.enumerated() {
            let to = bones.contents() + (slot * Self.figureLimit + i) * Self.boneBytes
            f.write(rules.looks[f.look], from: storedBones.contents().assumingMemoryBound(to: SIMD4<Float>.self) + boneStart[f.look], to: to.assumingMemoryBound(to: SIMD4<Float>.self))
            let p = sun * SIMD4(f.at + Point(0, 0, 60), 1) * Self.reach
            low = simd_min(low, SIMD2(p.x, p.y)); high = simd_max(high, SIMD2(p.x, p.y))
        }
        // Sizes come in steps and the middle moves by whole dots, so that still shadows do not shimmer while someone walks.
        let gap = high - low, need = max(gap.x, gap.y) / 2 + 150
        let side = min(160 * pow(2, (log2(need / 160) * 2).rounded(.up) / 2), Self.reach), size = Float(crowdShadows.width), dot = 2 * side / size
        let middle = ((low + high) / 2 / (dot * 16)).rounded(.toNearestOrAwayFromZero) * dot * 16
        let fit = simd_float4x4(rows: [SIMD4(Self.reach / side, 0, 0, -middle.x / side), SIMD4(0, Self.reach / side, 0, -middle.y / side), SIMD4(0, 0, 1, 0), SIMD4(0, 0, 0, 1)])
        return (near.map(\.look), fit * sun, dot)
    }

    private func drawFigures(_ e: MTL4RenderCommandEncoder, _ looks: [Int], shadow: Bool) {
        for look in Set(looks).sorted() {
            let first = looks.firstIndex(of: look)!, count = looks.filter { $0 == look }.count
            for (d, cut, pipeline) in figureDraws[look] {
                e.setRenderPipelineState(!shadow ? pipeline : cut ? figureShadowCutout : figureShadow)
                e.drawIndexedPrimitives(primitiveType: .triangle, indexCount: d[2], indexType: .uint32,
                                        indexBuffer: figureIndices.gpuAddress + UInt64(d[1] * 4), indexBufferLength: figureIndices.length - d[1] * 4,
                                        instanceCount: count, baseVertex: 0, baseInstance: first)
            }
        }
    }

    /// Encode and submit one frame. A drawable is presented; a plain texture is only filled.
    func render(to target: MTLTexture, camera: Camera, figures: [Figure] = [], overlay: [Mark] = [], drawable: CAMetalDrawable? = nil) {
        let next = frame + 1
        // The GPU may still read this frame's share of the buffers. If it does not finish in time, leave them alone and try again later.
        if next > UInt64(Self.ahead), !done.wait(untilSignaledValue: next - UInt64(Self.ahead), timeoutMS: 2000) { return }
        frame = next
        let slot = Int(frame % UInt64(Self.ahead)), allocator = allocators[slot], at = slot * 1024
        allocator.reset()
        let (colour, depth) = attachments(target.width, target.height)

        // One fixed square covers the playable area from the sun's side.
        let f = -sunDirection, r = simd_normalize(cross(SIMD3<Float>(0, 0, 1), f)), reach = Self.reach, deep: Float = 16000
        let scale = simd_float4x4(diagonal: SIMD4(1 / reach, 1 / reach, 1 / deep, 1))
        let sun = scale * Camera.look(sunDirection * deep / 2, f, r)
        let view = camera.projection(Float(target.width) / Float(target.height))
        let (looks, crowd, dot) = pose(figures, view: view, sun: sun, slot: slot)
        var uniform = Frame(view: view, sun: sun, crowd: crowd, eye: SIMD4(camera.eye, camera.cut), sunDirection: SIMD4(sunDirection, dot))
        table.setAddress(bones.gpuAddress + UInt64(slot * Self.figureLimit * Self.boneBytes), index: 9)
        (uniforms.contents() + at).copyMemory(from: &uniform, byteCount: MemoryLayout<Frame>.size)
        table.setAddress(uniforms.gpuAddress + UInt64(at), index: 3)
        table.setAddress(shown.gpuAddress, index: 5)
        let lists = cull(view, eye: camera.eye, cut: camera.cut, slot: slot)
        let markCount = min(overlay.count, Self.markLimit), markStart = slot * Self.markLimit * MemoryLayout<Mark>.stride
        overlay.withUnsafeBytes { raw in
            if markCount > 0 { (markBuffer.contents() + markStart).copyMemory(from: raw.baseAddress!, byteCount: markCount * MemoryLayout<Mark>.stride) }
        }
        table.setAddress(markBuffer.gpuAddress + UInt64(markStart), index: 6)

        command.beginCommandBuffer(allocator: allocator)
        if shadowCut != camera.cut {  // redraw the map's shadows only when the cut changes or something breaks
            shadowCut = camera.cut
            let p = MTL4RenderPassDescriptor()
            p.depthAttachment.texture = shadows; p.depthAttachment.loadAction = .clear
            p.depthAttachment.clearDepth = 1; p.depthAttachment.storeAction = .store
            let e = command.makeRenderCommandEncoder(descriptor: p)!
            e.barrier(afterQueueStages: .fragment, beforeStages: .fragment, visibilityOptions: .device)  // the last frame may still read it
            e.setDepthStencilState(write)
            table.setAddress(uniforms.gpuAddress + UInt64(at + MemoryLayout<simd_float4x4>.stride), index: 4)
            e.setArgumentTable(table, stages: [.vertex, .fragment])
            for g in groups where !g.blended {
                e.setRenderPipelineState(g.cut ? shadowCutout : shadow)
                draw(e, g.range)
            }
            e.barrier(afterStages: .fragment, beforeQueueStages: .fragment, visibilityOptions: .device)
            e.endEncoding()
        }
        if !looks.isEmpty {  // soldiers move, so their own small shadow map is drawn every frame
            let p = MTL4RenderPassDescriptor()
            p.depthAttachment.texture = crowdShadows; p.depthAttachment.loadAction = .clear
            p.depthAttachment.clearDepth = 1; p.depthAttachment.storeAction = .store
            let e = command.makeRenderCommandEncoder(descriptor: p)!
            e.barrier(afterQueueStages: .fragment, beforeStages: .fragment, visibilityOptions: .device)
            e.setDepthStencilState(write)
            table.setAddress(uniforms.gpuAddress + UInt64(at + MemoryLayout<simd_float4x4>.stride * 2), index: 4)
            e.setArgumentTable(table, stages: [.vertex, .fragment])
            drawFigures(e, looks, shadow: true)
            e.barrier(afterStages: .fragment, beforeQueueStages: .fragment, visibilityOptions: .device)
            e.endEncoding()
        }
        let p = MTL4RenderPassDescriptor()
        let c = p.colorAttachments[0]!
        c.texture = colour; c.resolveTexture = target; c.loadAction = .clear; c.storeAction = .multisampleResolve
        c.clearColor = MTLClearColor(red: 0.62, green: 0.70, blue: 0.79, alpha: 1)
        p.depthAttachment.texture = depth; p.depthAttachment.loadAction = .clear
        p.depthAttachment.clearDepth = 1; p.depthAttachment.storeAction = .dontCare
        let e = command.makeRenderCommandEncoder(descriptor: p)!
        table.setAddress(uniforms.gpuAddress + UInt64(at), index: 4)
        e.setArgumentTable(table, stages: [.vertex, .fragment])
        e.setDepthStencilState(write)
        drawFigures(e, looks, shadow: false)
        for g in groups {
            e.setRenderPipelineState(g.pipeline); e.setDepthStencilState(g.blended ? read : write)
            draw(e, g.range, lists)
        }
        if markCount > 0 {
            e.setRenderPipelineState(marks); e.setDepthStencilState(write)
            e.drawPrimitives(primitiveType: .triangle, vertexStart: 0, vertexCount: 6, instanceCount: markCount)
        }
        e.endEncoding()
        command.endCommandBuffer()

        let options = MTL4CommitOptions()
        options.addFeedbackHandler { [weak self] feedback in
            if let error = feedback.error { stop("The GPU reported an error: \(error)") }
            guard let self else { return }
            lock.withLock { self.gpuMilliseconds.append((feedback.gpuEndTime - feedback.gpuStartTime) * 1000) }
        }
        if let drawable { queue.waitForDrawable(drawable) }
        queue.commit([command], options: options)
        if let drawable { queue.signalDrawable(drawable) }
        queue.signalEvent(done, value: frame)
        drawable?.present()
    }

    func finish() { if frame > 0 { done.wait(untilSignaledValue: frame, timeoutMS: 5000) } }
    func times() -> [Double] { lock.withLock { gpuMilliseconds } }
}

final class MapView: NSView {
    let renderer: Renderer
    var camera: Camera
    private let metal = CAMetalLayer()
    private var stage: Stage
    private let hud = Hud()
    private var seed: UInt64
    private var pointer: SIMD2<Float>?, pressed: NSPoint?, dragged = false, clicked: CFTimeInterval?, director: Director
    private var held = Set<String>(), tapped: [String] = [], link: CADisplayLink?, last = CACurrentMediaTime()

    init(renderer: Renderer, camera: Camera, seed: UInt64, size: NSSize) {
        (self.renderer, self.camera, self.seed) = (renderer, camera, seed)
        stage = Stage(field: renderer.field, script: renderer.rules, seed: seed)
        stage.aside = true
        director = Director(at: stage.shown[stage.chosen])
        super.init(frame: NSRect(origin: .zero, size: size))
        metal.device = renderer.device; metal.pixelFormat = Renderer.colour
        metal.maximumDrawableCount = Renderer.ahead
        layer = metal; wantsLayer = true
        hud.frame = bounds
        hud.autoresizingMask = [.width, .height]
        hud.press = { [weak self] in self?.tapped.append($0) }
        hud.pick = { [weak self] in self?.stage.pick($0) }
        addSubview(hud)
        renderer.queue.addResidencySet(metal.residencySet)
    }
    required init?(coder: NSCoder) { nil }
    override var acceptsFirstResponder: Bool { true }

    override func viewDidMoveToWindow() {
        guard window != nil else { link?.invalidate(); return }
        link = displayLink(target: self, selector: #selector(tick))
        link?.add(to: .main, forMode: .common)
    }

    override func keyDown(with event: NSEvent) {
        guard !event.isARepeat, let k = event.characters(byApplyingModifiers: [])?.lowercased() else { return }
        held.insert(k); tapped.append(k)  // a quick tap can be over before the next frame
    }
    override func keyUp(with event: NSEvent) { if let k = event.characters(byApplyingModifiers: [])?.lowercased() { held.remove(k) } }
    override func resignFirstResponder() -> Bool { held.removeAll(); return true }
    override func scrollWheel(with event: NSEvent) {
        // A wheel moves in clicks and a trackpad in points.
        director.zoom(steps: -Float(event.scrollingDeltaY) * (event.hasPreciseScrollingDeltas ? 0.03 : 1))
    }
    override func updateTrackingAreas() {
        trackingAreas.forEach(removeTrackingArea)
        addTrackingArea(NSTrackingArea(rect: bounds, options: [.mouseMoved, .activeInKeyWindow, .inVisibleRect], owner: self))
        super.updateTrackingAreas()
    }
    private func point(_ event: NSEvent) -> SIMD2<Float> {
        let p = convert(event.locationInWindow, from: nil)
        return SIMD2(Float(p.x / max(bounds.width, 1)) * 2 - 1, Float(p.y / max(bounds.height, 1)) * 2 - 1)
    }
    override func mouseMoved(with event: NSEvent) { pointer = point(event) }
    override func mouseDown(with event: NSEvent) { (dragged, pressed) = (false, event.locationInWindow) }
    override func mouseUp(with event: NSEvent) {
        pointer = point(event)
        if !dragged { clicked = CACurrentMediaTime() }
    }
    private func aim() {
        guard let pointer else { return }
        stage.point(from: camera.eye, along: camera.ray(pointer, aspect: Float(bounds.width / max(bounds.height, 1))), below: camera.cut)
    }
    override func mouseDragged(with event: NSEvent) {
        // A hand that shakes a little still means a click.
        if let p = pressed, !dragged, hypot(event.locationInWindow.x - p.x, event.locationInWindow.y - p.y) < 6 { return }
        dragged = true
        director.turn(by: Float(event.deltaX) * 0.35, tilt: Float(event.deltaY) * 0.35)
    }

    @objc private func tick() {
        let now = CACurrentMediaTime(), dt = Float(min(now - last, 0.1))
        last = now
        func axis(_ plus: String, _ minus: String) -> Float { (held.contains(plus) ? 1 : 0) - (held.contains(minus) ? 1 : 0) }
        // The pointer at the edge of the window scrolls too.
        let edge = window?.isKeyWindow == true ? pointer ?? .zero : .zero, limit: Float = 0.997
        func push(_ v: Float) -> Float { abs(v) > limit ? (v > 0 ? 1 : -1) : 0 }
        director.scroll(ahead: min(max(axis("w", "s") + push(edge.y), -1), 1), side: min(max(axis("d", "a") + push(edge.x), -1), 1), dt)
        for key in tapped {
            switch key {
            case "q": director.turn(quarters: 1)
            case "e": director.turn(quarters: -1)
            case "t": director.zoom(steps: 1)
            case "g": director.zoom(steps: -1)
            case "[": director.storey(-1)
            case "]": director.storey(1)
            case "v": director.battleViews.toggle()
            default: break
            }
        }
        let scale = window?.backingScaleFactor ?? 1
        let size = CGSize(width: max(bounds.width * scale, 1), height: max(bounds.height * scale, 1))
        if metal.drawableSize != size { metal.drawableSize = size; metal.contentsScale = scale }
        guard let drawable = metal.nextDrawable() else { return }
        stage.advance(dt)
        let view = director.advance(dt, stage)
        camera.show(view, aspect: Float(size.width / size.height))
        renderer.speaker?.advance(dt, new: stage.takeSounds(), mood: stage.mood, eye: view.eye, ahead: view.ahead)
        camera.cut = director.cut(stage)
        aim()
        if let at = clicked, !stage.busy {  // a click just before the playback ends still counts
            clicked = nil
            if now - at < 1 { aim(); stage.click() }
        }
        let early = stage.busy ? tapped.last { ["\t", "1", "2", "3", "4", "5", "6", "f"].contains($0) } : nil  // pressed during playback, so it waits
        for key in tapped { _ = stage.press(key) }
        if tapped.contains("r"), stage.battle.winner != nil {
            seed += 1
            stage = Stage(field: renderer.field, script: renderer.rules, seed: seed)
            stage.aside = true
            director = Director(at: stage.shown[stage.chosen])
        }
        tapped = early.map { [$0] } ?? []
        hud.screen = stage.screen()
        renderer.hide(stage.broken)
        renderer.veiled = director.inTheWay(View(eye: camera.eye, ahead: camera.forward, spread: 60), stage)
        renderer.render(to: drawable.texture, camera: camera, figures: stage.figures(), overlay: stage.marks(plan: !director.isClose), drawable: drawable)
    }
}

final class Delegate: NSObject, NSApplicationDelegate {
    func applicationShouldTerminateAfterLastWindowClosed(_ app: NSApplication) -> Bool { true }
}

var words = Array(CommandLine.arguments.dropFirst()), options: [String: String] = [:], path: String?
while !words.isEmpty {
    let word = words.removeFirst()
    if word.hasPrefix("--") { guard !words.isEmpty else { stop("\(word) needs a value.") }; options[word] = words.removeFirst() } else { path = word }
}
guard let path else {
    stop("""
        usage: viewer MAP.pack [--camera x,y,z,turn,tilt,distance] [--cut HEIGHT] [--size WxH] [--seed N]
                      [--shot OUT.png [--frames N] [--hud yes] [--play yes | --moment squad|walk|enemy|aim|shot|fallen|broken]]
        """)
}
var camera = Camera()
if let c = options["--camera"]?.split(separator: ",").compactMap({ Float($0) }) {
    guard c.count == 6 else { stop("--camera needs six numbers.") }
    camera = Camera(target: SIMD3(c[0], c[1], c[2]), turn: c[3], tilt: c[4], distance: c[5])
}
if let cut = options["--cut"].flatMap({ Float($0) }) { camera.cut = cut }
let size = (options["--size"] ?? "1600x900").split(separator: "x").compactMap { Int($0) }
guard size.count == 2, size.min()! > 0 else { stop("--size needs WIDTHxHEIGHT.") }

let started = CACurrentMediaTime()
let shaders = URL(fileURLWithPath: CommandLine.arguments[0]).deletingLastPathComponent().appendingPathComponent("Shaders.metal")
let renderer = try Renderer(pack: URL(fileURLWithPath: path), shaders: shaders)
print(String(format: "Loaded in %.2f s on %@, %.0f MB of GPU memory", CACurrentMediaTime() - started, renderer.device.name,
             Double(renderer.device.currentAllocatedSize) / 1e6))

let seed = options["--seed"].flatMap { UInt64($0) } ?? 1
if let n = options["--autoplay"].flatMap({ Int($0) }) { autoplay(field: renderer.field, script: renderer.rules, first: seed, battles: n); exit(0) }

if let shot = options["--shot"] {
    var stage = options["--play"] == nil ? nil : Stage(field: renderer.field, script: renderer.rules, seed: seed)
    if let name = options["--moment"] {
        guard let (found, view) = moment(name, field: renderer.field, script: renderer.rules, seed: seed) else { stop("There is no moment \(name) in this battle.") }
        stage = found
        if options["--camera"] == nil { camera = view }
        print("Camera \([camera.target.x, camera.target.y, camera.target.z, camera.turn, camera.tilt, camera.distance].map { String(format: "%.2f", $0) }.joined(separator: ","))")
    }
    let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: Renderer.colour, width: size[0], height: size[1], mipmapped: false)
    d.usage = .renderTarget; d.storageMode = .shared
    let target = renderer.device.makeTexture(descriptor: d)!
    renderer.residency.addAllocation(target); renderer.residency.commit()
    renderer.hide(stage?.broken ?? [])
    for _ in 0..<(options["--frames"].flatMap { Int($0) } ?? 1) { renderer.render(to: target, camera: camera, figures: stage?.figures() ?? [], overlay: stage?.marks(plan: options["--moment"] == nil) ?? []) }
    renderer.finish()
    Thread.sleep(forTimeInterval: 0.1)  // timing reports arrive just after the work
    let times = renderer.times()
    print(String(format: "First frame %.2f ms on the GPU", times.first ?? 0))
    if times.count > 20 {
        let rest = times.dropFirst(10).sorted()
        print(String(format: "Next frames: median %.2f ms, slowest %.2f ms, %d frames", rest[rest.count / 2], rest.last!, rest.count))
    }
    var bytes = [UInt8](repeating: 0, count: size[0] * size[1] * 4)
    target.getBytes(&bytes, bytesPerRow: size[0] * 4, from: MTLRegionMake2D(0, 0, size[0], size[1]), mipmapLevel: 0)
    let info = CGBitmapInfo.byteOrder32Little.rawValue | CGImageAlphaInfo.noneSkipFirst.rawValue
    guard let context = CGContext(data: &bytes, width: size[0], height: size[1], bitsPerComponent: 8, bytesPerRow: size[0] * 4,
                                  space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: info),
          let file = CGImageDestinationCreateWithURL(URL(fileURLWithPath: shot) as CFURL, UTType.png.identifier as CFString, 1, nil)
    else { stop("Could not make the picture.") }
    if let stage, options["--hud"] != nil {
        let hud = Hud(frame: NSRect(x: 0, y: 0, width: size[0], height: size[1]))
        hud.screen = stage.screen()
        if let sheet = hud.bitmapImageRepForCachingDisplay(in: hud.bounds) {
            hud.cacheDisplay(in: hud.bounds, to: sheet)
            if let panels = sheet.cgImage { context.draw(panels, in: hud.bounds) }
        }
    }
    guard let image = context.makeImage() else { stop("Could not make the picture.") }
    CGImageDestinationAddImage(file, image, nil)
    guard CGImageDestinationFinalize(file) else { stop("Could not save the picture.") }
    exit(0)
}

let app = NSApplication.shared, delegate = Delegate()
app.setActivationPolicy(.regular)
app.delegate = delegate
let view = MapView(renderer: renderer, camera: camera, seed: seed, size: NSSize(width: size[0], height: size[1]))
let window = NSWindow(contentRect: view.frame, styleMask: [.titled, .closable, .miniaturizable, .resizable], backing: .buffered, defer: false)
window.title = "Gatecrasher map viewer"
window.contentView = view
window.makeFirstResponder(view)
window.center(); window.makeKeyAndOrderFront(nil)
app.activate(ignoringOtherApps: true)
app.run()
