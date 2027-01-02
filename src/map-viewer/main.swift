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
        let name, base, blend: String
        let diffuse, normal, masks, specular: Int
        let tile: [Float]
        let scalars: [String: Float]
        let vectors: [String: [Float]]
    }
    let vertices, indices, instances, places, triangles: [Int]
    let rules: Stage.Rules
    let textures: [Texture]
    let materials: [Material]
    let draws: [[Int]]
}

// These match the structs in Shaders.metal.
struct Instance { var row0, row1, row2, row3: SIMD4<Float>; var material: UInt32; var pad: (UInt32, UInt32, UInt32) = (0, 0, 0) }
struct Material {
    var diffuse = MTLResourceID(), normal = MTLResourceID(), masks = MTLResourceID(), specular = MTLResourceID()
    var tint = SIMD4<Float>(0, 0, 0, 0), glow = SIMD4<Float>(0, 0, 0, 0)
    var tile = SIMD2<Float>(1, 1)
    var flags: UInt32 = 0, pad: UInt32 = 0
}
struct Frame { var view, sun: simd_float4x4; var eye, sunDirection: SIMD4<Float> }
enum Flag { static let diffuse: UInt32 = 1, normal: UInt32 = 2, masks: UInt32 = 4, masked: UInt32 = 8, blended: UInt32 = 16, glow: UInt32 = 32, specular: UInt32 = 64, leaf: UInt32 = 128 }

struct Camera {
    var target = SIMD3<Float>(700, 200, 100), turn: Float = 0.75, tilt: Float = 0.75, distance: Float = 3600, cut: Float = 1e6

    var eye: SIMD3<Float> { target - forward * distance }
    var forward: SIMD3<Float> { SIMD3(cos(turn) * cos(tilt), sin(turn) * cos(tilt), -sin(tilt)) }
    var right: SIMD3<Float> { SIMD3(-sin(turn), cos(turn), 0) }  // the engine's axes are left handed

    static func look(_ eye: SIMD3<Float>, _ f: SIMD3<Float>, _ r: SIMD3<Float>) -> simd_float4x4 {
        let u = cross(f, r)
        return simd_float4x4(rows: [SIMD4(r, -dot(r, eye)), SIMD4(u, -dot(u, eye)), SIMD4(f, -dot(f, eye)), SIMD4(0, 0, 0, 1)])
    }

    static let spread = tan(Float(25) * .pi / 180)  // half the height of the view, one unit away

    /// Direction through a point on screen, where both axes run from -1 to 1.
    func ray(_ p: SIMD2<Float>, aspect: Float) -> SIMD3<Float> {
        simd_normalize(forward + right * p.x * aspect * Camera.spread + cross(forward, right) * p.y * Camera.spread)
    }

    func projection(_ aspect: Float) -> simd_float4x4 {
        let near: Float = 16, far: Float = 60000, s = 1 / Camera.spread
        let p = simd_float4x4(rows: [SIMD4(s / aspect, 0, 0, 0), SIMD4(0, s, 0, 0),
                                     SIMD4(0, 0, far / (far - near), -near * far / (far - near)), SIMD4(0, 0, 1, 0)])
        return p * Camera.look(eye, forward, right)
    }
}

extension SIMD4<Float> { var xyz: SIMD3<Float> { SIMD3(x, y, z) } }

final class Renderer {
    static let colour = MTLPixelFormat.bgra8Unorm, samples = 4, ahead = 3, markLimit = 16384
    let device: MTLDevice, queue: MTL4CommandQueue, residency: MTLResidencySet, table: MTL4ArgumentTable
    let allocators: [MTL4CommandAllocator], command: MTL4CommandBuffer, done: MTLSharedEvent
    let solid, cutout, blended, marks, shadow, shadowCutout: MTLRenderPipelineState
    let write, read: MTLDepthStencilState
    let indices, uniforms, shown, markBuffer: MTLBuffer
    let shadows: MTLTexture
    let draws: [[Int]], firstCutout, firstBlended, indexBytes: Int
    let spheres: [SIMD4<Float>], field: Field, rules: Stage.Rules
    let sunDirection = simd_normalize(SIMD3<Float>(-0.45, -0.35, 0.82))
    var targets: (colour: MTLTexture, depth: MTLTexture)?
    var frame: UInt64 = 0, shadowCut: Float = .nan
    private(set) var gpuMilliseconds: [Double] = []
    private let lock = NSLock()
    private var keep: [MTLAllocation] = []

    init(pack url: URL, shaders: URL) throws {
        guard let device = MTLCreateSystemDefaultDevice(), device.supportsFamily(.metal4),
              let queue = device.makeMTL4CommandQueue(), let command = device.makeCommandBuffer(),
              let done = device.makeSharedEvent() else { stop("This Mac does not support Metal 4.") }
        (self.device, self.queue, self.command, self.done) = (device, queue, command, done)
        allocators = (0..<Self.ahead).map { _ in device.makeCommandAllocator()! }
        residency = try device.makeResidencySet(descriptor: MTLResidencySetDescriptor())

        let data = try Data(contentsOf: url, options: .alwaysMapped)
        func number(_ at: Int) -> Int { data.withUnsafeBytes { Int($0.loadUnaligned(fromByteOffset: at, as: UInt64.self)) } }
        guard data.count > 24, data.prefix(7) == Data("GCPACK1".utf8) else { stop("Not a map pack.") }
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
                "PF_DXT5": (.bc3_rgba, .bc3_rgba_srgb, 16), "PF_BC5": (.bc5_rgUnorm, .bc5_rgUnorm, 16)]
            guard let (linear, srgb, block) = formats[t.format] else { throw CocoaError(.fileReadCorruptFile) }
            let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: t.srgb ? srgb : linear, width: t.mips[0][0], height: t.mips[0][1], mipmapped: false)
            // Levels below one 4x4 block add nothing here, so stop there.
            let mips = t.mips.filter { $0[0] >= 4 && $0[1] >= 4 }
            d.mipmapLevelCount = max(mips.count, 1)
            d.storageMode = .shared
            let texture = device.makeTexture(descriptor: d)!
            data.withUnsafeBytes { raw in
                for (level, m) in (mips.isEmpty ? [t.mips[0]] : mips).enumerated() {
                    texture.replace(region: MTLRegionMake2D(0, 0, m[0], m[1]), mipmapLevel: level,
                                    withBytes: raw.baseAddress! + m[2], bytesPerRow: (m[0] + 3) / 4 * block)
                }
            }
            return texture
        }

        func vector(_ v: [Float]?) -> SIMD4<Float>? { v.map { SIMD4($0[0], $0[1], $0[2], $0[3]) } }
        let materials = pack.materials.map { m -> Material in
            var o = Material()
            o.tile = SIMD2(m.tile[0], m.tile[1])
            if m.diffuse >= 0 { o.diffuse = textures[m.diffuse].gpuResourceID; o.flags |= Flag.diffuse }
            if m.normal >= 0 { o.normal = textures[m.normal].gpuResourceID; o.flags |= Flag.normal }
            if m.masks >= 0 { o.masks = textures[m.masks].gpuResourceID; o.flags |= Flag.masks }
            if m.specular >= 0 { o.specular = textures[m.specular].gpuResourceID; o.flags |= Flag.specular }
            if let tint = vector(m.vectors["TintColor"]) { o.tint = SIMD4(tint.x, tint.y, tint.z, 1) }
            if let glow = vector(m.vectors["EmissiveColor"]), let scale = m.scalars["EmissiveScale"],
               m.masks >= 0, pack.textures[m.masks].format == "PF_DXT5" {
                o.glow = SIMD4(glow.x, glow.y, glow.z, scale); o.flags |= Flag.glow
            }
            let glass = m.base.contains("Glass") && !m.base.contains("Opaque")
            // Most masked materials keep roughness in the colour texture's alpha, so they are drawn solid.
            // Plants are cut out by the blue mask channel, and signs by alpha.
            if glass || m.blend == "BLEND_Translucent" {
                o.flags |= Flag.blended
            } else if m.base.contains("Vegetations"), m.masks >= 0 {
                o.flags |= Flag.masked | Flag.leaf
            } else if m.base.contains("Signage"), m.blend == "BLEND_Masked" {
                o.flags |= Flag.masked
            }
            return o
        }
        let instances = device.makeBuffer(length: pack.instances[1] * MemoryLayout<Instance>.stride, options: .storageModeShared)!
        data.withUnsafeBytes { raw in
            let out = instances.contents().bindMemory(to: Instance.self, capacity: pack.instances[1])
            for d in pack.draws {
                for i in d[4]..<d[4] + d[5] {
                    let m = raw.loadUnaligned(fromByteOffset: pack.instances[0] + i * 64, as: simd_float4x4.self)
                    out[i] = Instance(row0: m[0], row1: m[1], row2: m[2], row3: m[3], material: UInt32(d[0]))
                }
            }
        }
        let groups = [0, Flag.masked, Flag.blended].map { kind in
            pack.draws.filter { materials[$0[0]].flags & (Flag.masked | Flag.blended) == kind }
        }
        draws = groups.flatMap { $0 }
        (firstCutout, firstBlended) = (groups[0].count, groups[0].count + groups[1].count)

        // A sphere around every drawn object, so objects outside the view can be skipped.
        let corners = vertices.contents(), order = indices.contents().bindMemory(to: UInt32.self, capacity: pack.indices[1])
        var spheres = [SIMD4<Float>](repeating: .zero, count: pack.instances[1])
        let placed = instances.contents().bindMemory(to: Instance.self, capacity: pack.instances[1])
        for d in draws {
            var low = SIMD3<Float>(repeating: .infinity), high = -low
            for i in d[1]..<d[1] + d[2] {
                let p = corners.loadUnaligned(fromByteOffset: (d[3] + Int(order[i])) * 32, as: (Float, Float, Float).self)
                low = simd_min(low, SIMD3(p.0, p.1, p.2)); high = simd_max(high, SIMD3(p.0, p.1, p.2))
            }
            let middle = (low + high) / 2, radius = simd_length(high - low) / 2
            for i in d[4]..<d[4] + d[5] {
                let m = placed[i], stretch = [m.row0, m.row1, m.row2].map { simd_length($0.xyz) }.max()!
                spheres[i] = SIMD4(m.row0.xyz * middle.x + m.row1.xyz * middle.y + m.row2.xyz * middle.z + m.row3.xyz, radius * stretch)
            }
        }
        self.spheres = spheres
        shown = device.makeBuffer(length: (Self.ahead + 1) * spheres.count * 4, options: .storageModeShared)!
        let all = shown.contents().bindMemory(to: UInt32.self, capacity: spheres.count)
        for i in 0..<spheres.count { all[i] = UInt32(i) }  // the first part lists everything, for shadows
        markBuffer = device.makeBuffer(length: Self.ahead * Self.markLimit * MemoryLayout<Mark>.stride, options: .storageModeShared)!
        let places = (0..<pack.places[1]).map { i in
            data.withUnsafeBytes { raw in
                let at = pack.places[0] + i * 32
                func whole(_ k: Int) -> Int { Int(raw.loadUnaligned(fromByteOffset: at + k, as: Int32.self)) }
                func real(_ k: Int) -> Float { raw.loadUnaligned(fromByteOffset: at + k, as: Float.self) }
                return Place(position: SIMD3(real(0), real(4), real(8)), step: [whole(12), whole(16), whole(20), whole(24)],
                             cover: (28..<32).map { Int(raw[at + $0]) })
            }
        }
        let triangles = data.withUnsafeBytes { raw in
            (0..<pack.triangles[1] * 3).map { i in
                let p = raw.loadUnaligned(fromByteOffset: pack.triangles[0] + i * 12, as: (Float, Float, Float).self)
                return Point(p.0, p.1, p.2)
            }
        }
        (field, rules) = (Field(places: places, triangles: triangles), pack.rules)
        let materialBuffer = device.makeBuffer(bytes: materials, length: materials.count * MemoryLayout<Material>.stride, options: .storageModeShared)!
        uniforms = device.makeBuffer(length: Self.ahead * 1024, options: .storageModeShared)!

        let sd = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .depth32Float, width: 4096, height: 4096, mipmapped: false)
        sd.usage = [.renderTarget, .shaderRead]; sd.storageMode = .private
        shadows = device.makeTexture(descriptor: sd)!

        let library = try device.makeLibrary(source: String(contentsOf: shaders, encoding: .utf8), options: nil)
        let compiler = try device.makeCompiler(descriptor: MTL4CompilerDescriptor())
        func pipeline(_ fragment: String?, vertex: String = "surface_vertex", colour: Bool = true, blend: Bool = false) throws -> MTLRenderPipelineState {
            func function(_ name: String) -> MTL4LibraryFunctionDescriptor {
                let f = MTL4LibraryFunctionDescriptor(); f.library = library; f.name = name; return f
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
                    c.sourceRGBBlendFactor = .sourceAlpha; c.destinationRGBBlendFactor = .oneMinusSourceAlpha
                    c.sourceAlphaBlendFactor = .zero; c.destinationAlphaBlendFactor = .one
                }
            }
            return try compiler.makeRenderPipelineState(descriptor: d)
        }
        solid = try pipeline("surface_fragment")
        cutout = try pipeline("cutout_fragment")
        blended = try pipeline("surface_fragment", blend: true)
        marks = try pipeline("mark_fragment", vertex: "mark_vertex", blend: true)
        shadow = try pipeline(nil, colour: false)
        shadowCutout = try pipeline("shadow_cutout", colour: false)
        func depth(_ write: Bool) -> MTLDepthStencilState {
            let d = MTLDepthStencilDescriptor(); d.depthCompareFunction = .lessEqual; d.isDepthWriteEnabled = write
            return device.makeDepthStencilState(descriptor: d)!
        }
        (write, read) = (depth(true), depth(false))

        let td = MTL4ArgumentTableDescriptor(); td.maxBufferBindCount = 7; td.maxTextureBindCount = 1
        table = try device.makeArgumentTable(descriptor: td)
        table.setAddress(vertices.gpuAddress, index: 0)
        table.setAddress(instances.gpuAddress, index: 1)
        table.setAddress(materialBuffer.gpuAddress, index: 2)
        table.setTexture(shadows.gpuResourceID, index: 0)

        keep = [vertices, indices, instances, materialBuffer, uniforms, shown, markBuffer, shadows] + textures
        residency.addAllocations(keep)
        residency.commit()
        residency.requestResidency()
        queue.addResidencySet(residency)
    }

    private func attachments(_ w: Int, _ h: Int) -> (colour: MTLTexture, depth: MTLTexture) {
        if let t = targets, t.colour.width == w, t.colour.height == h { return t }
        finish()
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
                if s.z - s.w > cut || s.w < simd_distance(s.xyz, eye) * 0.0012 { continue }
                if planes.allSatisfy({ simd_dot($0, p) > -s.w }) { list[next] = UInt32(i); next += 1 }
            }
            return (first, next - first)
        }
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

    /// Encode and submit one frame. A drawable is presented; a plain texture is only filled.
    func render(to target: MTLTexture, camera: Camera, overlay: [Mark] = [], drawable: CAMetalDrawable? = nil) {
        frame += 1
        if frame > UInt64(Self.ahead) { done.wait(untilSignaledValue: frame - UInt64(Self.ahead), timeoutMS: 2000) }
        let slot = Int(frame % UInt64(Self.ahead)), allocator = allocators[slot], at = slot * 1024
        allocator.reset()
        let (colour, depth) = attachments(target.width, target.height)

        // One fixed square covers the playable area from the sun's side.
        let f = -sunDirection, r = simd_normalize(cross(SIMD3<Float>(0, 0, 1), f)), reach: Float = 5600, deep: Float = 16000
        let scale = simd_float4x4(diagonal: SIMD4(1 / reach, 1 / reach, 1 / deep, 1))
        let sun = scale * Camera.look(sunDirection * deep / 2, f, r)
        let view = camera.projection(Float(target.width) / Float(target.height))
        var uniform = Frame(view: view, sun: sun, eye: SIMD4(camera.eye, camera.cut), sunDirection: SIMD4(sunDirection, 0))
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
        if shadowCut != camera.cut {  // nothing in the map moves, so redraw shadows only when the cut changes
            shadowCut = camera.cut
            let p = MTL4RenderPassDescriptor()
            p.depthAttachment.texture = shadows; p.depthAttachment.loadAction = .clear
            p.depthAttachment.clearDepth = 1; p.depthAttachment.storeAction = .store
            let e = command.makeRenderCommandEncoder(descriptor: p)!
            e.setRenderPipelineState(shadow); e.setDepthStencilState(write)
            table.setAddress(uniforms.gpuAddress + UInt64(at + MemoryLayout<simd_float4x4>.stride), index: 4)
            e.setArgumentTable(table, stages: [.vertex, .fragment])
            draw(e, 0..<firstCutout)
            e.setRenderPipelineState(shadowCutout)
            draw(e, firstCutout..<firstBlended)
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
        e.setRenderPipelineState(solid); e.setDepthStencilState(write)
        draw(e, 0..<firstCutout, lists)
        e.setRenderPipelineState(cutout)
        draw(e, firstCutout..<firstBlended, lists)
        e.setRenderPipelineState(blended); e.setDepthStencilState(read)
        draw(e, firstBlended..<draws.count, lists)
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
    private let label = NSTextField(wrappingLabelWithString: "")
    private var seed: UInt64
    private var pointer: SIMD2<Float>?, dragged = false, goal: SIMD3<Float>?
    private var held = Set<String>(), link: CADisplayLink?, last = CACurrentMediaTime()

    init(renderer: Renderer, camera: Camera, seed: UInt64, size: NSSize) {
        (self.renderer, self.camera, self.seed) = (renderer, camera, seed)
        stage = Stage(field: renderer.field, rules: renderer.rules, seed: seed)
        super.init(frame: NSRect(origin: .zero, size: size))
        metal.device = renderer.device; metal.pixelFormat = Renderer.colour
        metal.maximumDrawableCount = Renderer.ahead
        layer = metal; wantsLayer = true
        label.font = .monospacedSystemFont(ofSize: 15, weight: .medium)
        label.textColor = .white
        label.drawsBackground = true; label.backgroundColor = NSColor.black.withAlphaComponent(0.6)
        label.frame = NSRect(x: 16, y: 16, width: size.width - 32, height: 44)
        label.autoresizingMask = [.width, .maxYMargin]
        addSubview(label)
        renderer.queue.addResidencySet(metal.residencySet)
    }
    required init?(coder: NSCoder) { nil }
    override var acceptsFirstResponder: Bool { true }

    override func viewDidMoveToWindow() {
        guard window != nil else { link?.invalidate(); return }
        link = displayLink(target: self, selector: #selector(tick))
        link?.add(to: .main, forMode: .common)
    }

    override func keyDown(with event: NSEvent) { if let k = event.charactersIgnoringModifiers?.lowercased() { held.insert(k) } }
    override func keyUp(with event: NSEvent) { if let k = event.charactersIgnoringModifiers?.lowercased() { held.remove(k) } }
    override func resignFirstResponder() -> Bool { held.removeAll(); return true }
    override func scrollWheel(with event: NSEvent) {
        camera.distance = min(max(camera.distance * exp(-Float(event.scrollingDeltaY) * 0.01), 300), 12000)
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
    override func mouseDown(with event: NSEvent) { dragged = false }
    override func mouseUp(with event: NSEvent) {
        pointer = point(event)
        if !dragged { aim(); stage.click() }
    }
    private func aim() {
        guard let pointer else { return }
        stage.point(from: camera.eye, along: camera.ray(pointer, aspect: Float(bounds.width / max(bounds.height, 1))), below: camera.cut)
    }
    override func mouseDragged(with event: NSEvent) {
        dragged = true
        camera.turn += Float(event.deltaX) * 0.006
        camera.tilt = min(max(camera.tilt + Float(event.deltaY) * 0.006, 0.08), 1.55)
    }

    @objc private func tick() {
        let now = CACurrentMediaTime(), dt = Float(min(now - last, 0.1))
        last = now
        func axis(_ plus: String, _ minus: String) -> Float { (held.contains(plus) ? 1 : 0) - (held.contains(minus) ? 1 : 0) }
        let ahead = SIMD3<Float>(cos(camera.turn), sin(camera.turn), 0)
        camera.target += (ahead * axis("w", "s") + camera.right * axis("d", "a")) * dt * camera.distance * 0.7
        camera.turn += axis("e", "q") * dt * 1.6
        // Each step is one storey, so roofs can be lifted off.
        for (key, step) in [("[", Float(-1)), ("]", 1)] where held.remove(key) != nil {
            let level = camera.cut > 2000 ? (step < 0 ? 3 : 99) : Int((camera.cut / 288).rounded()) + Int(step)
            camera.cut = level > 6 ? 1e6 : Float(max(level, 1)) * 288
        }
        let scale = window?.backingScaleFactor ?? 1
        let size = CGSize(width: max(bounds.width * scale, 1), height: max(bounds.height * scale, 1))
        if metal.drawableSize != size { metal.drawableSize = size; metal.contentsScale = scale }
        guard let drawable = metal.nextDrawable() else { return }
        aim()
        stage.advance(dt)
        for key in held where stage.press(key) { held.remove(key) }
        if held.remove("r") != nil, stage.battle.winner != nil {
            seed += 1
            stage = Stage(field: renderer.field, rules: renderer.rules, seed: seed)
        }
        if let focus = stage.takeFocus() { goal = focus }
        if let goal {  // glide to whoever is acting
            camera.target += (goal - camera.target) * min(dt * 5, 1)
            if simd_distance(goal, camera.target) < 4 || !held.isDisjoint(with: ["w", "a", "s", "d"]) { self.goal = nil }
        }
        let text = stage.status()
        if label.stringValue != text { label.stringValue = text }
        renderer.render(to: drawable.texture, camera: camera, overlay: stage.marks(), drawable: drawable)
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
                      [--shot OUT.png [--frames N] [--play yes]]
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
print(String(format: "Loaded in %.2f s on %@", CACurrentMediaTime() - started, renderer.device.name))

let seed = options["--seed"].flatMap { UInt64($0) } ?? 1

if let shot = options["--shot"] {
    let stage = options["--play"] == nil ? nil : Stage(field: renderer.field, rules: renderer.rules, seed: seed)
    let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: Renderer.colour, width: size[0], height: size[1], mipmapped: false)
    d.usage = .renderTarget; d.storageMode = .shared
    let target = renderer.device.makeTexture(descriptor: d)!
    renderer.residency.addAllocation(target); renderer.residency.commit()
    for _ in 0..<(options["--frames"].flatMap { Int($0) } ?? 1) { renderer.render(to: target, camera: camera, overlay: stage?.marks() ?? []) }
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
                                  space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: info), let image = context.makeImage(),
          let file = CGImageDestinationCreateWithURL(URL(fileURLWithPath: shot) as CFURL, UTType.png.identifier as CFString, 1, nil)
    else { stop("Could not make the picture.") }
    CGImageDestinationAddImage(file, image, nil)
    guard CGImageDestinationFinalize(file) else { stop("Could not save the picture.") }
    exit(0)
}

let app = NSApplication.shared, delegate = Delegate()
app.setActivationPolicy(.regular)
app.delegate = delegate
let view = MapView(renderer: renderer, camera: camera, seed: seed, size: NSSize(width: size[0], height: size[1]))
let window = NSWindow(contentRect: view.frame, styleMask: [.titled, .closable, .miniaturizable, .resizable], backing: .buffered, defer: false)
window.title = "Gatecrasher map (click moves, F aims, 1 fires, 2 overwatch, 3 reload, 4 hunker, Return ends turn)"
window.contentView = view
window.makeFirstResponder(view)
window.center(); window.makeKeyAndOrderFront(nil)
app.activate(ignoringOtherApps: true)
app.run()
