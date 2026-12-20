// Wintomac: a library for Windows games converted to Mac programs. Everything it does goes through
// tools/convert.py (the "wintomac" command). Built by tools/build_app.sh (make app).
import AppKit
import SwiftUI
import UniformTypeIdentifiers

// MARK: - Model

struct Game: Codable, Identifiable, Equatable {
    var id: String
    var name: String
    var exe: String
    var graphics: String
    var args: String
    var apis: [String]
    var converted: Bool
    var size: Int64
    var cache: Int64
    var missing: Bool
    var favorite: Bool
    var added: Int
    var played: Int
    var icon: String
    var cover: String
}

struct Job: Equatable {
    var step = "Starting"
    var number = 0
    var progress: Double?
}

enum Shelf: String, CaseIterable, Identifiable {
    case all = "All Games", favorites = "Favorites", ready = "Ready to Play", pending = "Not Converted"
    var id: String { rawValue }
    var symbol: String {
        switch self {
        case .all: "square.grid.2x2.fill"
        case .favorites: "star.fill"
        case .ready: "play.circle.fill"
        case .pending: "arrow.triangle.2.circlepath"
        }
    }
    func holds(_ g: Game) -> Bool {
        switch self {
        case .all: true
        case .favorites: g.favorite
        case .ready: g.converted
        case .pending: !g.converted
        }
    }
}

enum Order: String, CaseIterable, Identifiable {
    case name = "Name", played = "Recently Played", added = "Recently Added"
    var id: String { rawValue }
}

/// The checkout this app was built from, which holds the converter and the runtime.
let repo = URL(fileURLWithPath: Bundle.main.object(forInfoDictionaryKey: "WintomacRoot") as? String
               ?? FileManager.default.currentDirectoryPath)

func converter(_ args: [String]) -> Process {
    let p = Process()
    p.executableURL = URL(fileURLWithPath: "/usr/bin/env")
    let venv = repo.appendingPathComponent(".venv/bin/python").path
    let python = FileManager.default.isExecutableFile(atPath: venv) ? venv : "python3"
    p.arguments = [python, "-I", repo.appendingPathComponent("tools/convert.py").path, "--json"] + args
    var env = ProcessInfo.processInfo.environment
    env["PATH"] = "/opt/homebrew/bin:/usr/local/bin:" + (env["PATH"] ?? "/usr/bin:/bin")
    p.environment = env
    return p
}

/// Runs a short command. Returns its output, or throws with what it printed as the error.
func ask(_ args: [String]) async throws -> Data {
    try await Task.detached {
        let p = converter(args), out = Pipe(), err = Pipe()
        p.standardOutput = out
        p.standardError = err
        try p.run()
        let data = out.fileHandleForReading.readDataToEndOfFile()
        let errors = String(decoding: err.fileHandleForReading.readDataToEndOfFile(), as: UTF8.self)
        p.waitUntilExit()
        if p.terminationStatus != 0 {
            throw NSError(domain: "Wintomac", code: 1, userInfo: [NSLocalizedDescriptionKey:
                errors.replacingOccurrences(of: "ERROR ", with: "").trimmingCharacters(in: .whitespacesAndNewlines)])
        }
        return data
    }.value
}

@MainActor
final class Library: ObservableObject {
    @Published var games: [Game] = []
    @Published var shelf = Shelf.all
    @Published var order = Order.name
    @Published var search = ""
    @Published var opened: String?          // the game whose page is showing
    @Published var jobs: [String: Job] = [:]
    @Published var logs: [String: String] = [:]
    @Published var failed: Set<String> = []
    @Published var running: Set<String> = []
    @Published var error: String?
    private var processes: [String: Process] = [:]

    var shown: [Game] {
        let list = games.filter { shelf.holds($0) && (search.isEmpty || $0.name.localizedCaseInsensitiveContains(search)) }
        switch order {
        case .name: return list
        case .played: return list.sorted { $0.played > $1.played }
        case .added: return list.sorted { $0.added > $1.added }
        }
    }

    func refresh() async {
        do { games = try JSONDecoder().decode([Game].self, from: try await ask(["list"])) }
        catch { self.error = error.localizedDescription }
        if !games.contains(where: { $0.id == opened }) { opened = nil }
    }

    func perform(_ args: [String]) {
        Task {
            do { _ = try await ask(args) } catch { self.error = error.localizedDescription }
            await refresh()
        }
    }

    func add(_ url: URL) {
        Task {
            do {
                let g = try JSONDecoder().decode(Game.self, from: try await ask(["add", url.path]))
                await refresh()
                opened = g.id
            } catch { self.error = error.localizedDescription }
        }
    }

    func chooseGame() {
        let panel = NSOpenPanel()
        panel.message = "Choose a Windows game: its .exe file, or the folder it is in."
        panel.prompt = "Add Game"
        panel.canChooseDirectories = true
        panel.allowedContentTypes = [UTType(filenameExtension: "exe") ?? .data, .folder]
        if panel.runModal() == .OK, let url = panel.url { add(url) }
    }

    func chooseCover(_ id: String) {
        let panel = NSOpenPanel()
        panel.message = "Choose a picture for this game."
        panel.allowedContentTypes = [.image]
        if panel.runModal() == .OK, let url = panel.url { perform(["set", id, "--cover", url.path]) }
    }

    /// Starts "convert" or "play" and follows its output.
    private func start(_ command: String, _ id: String, onEnd: @escaping (Int32) -> Void) {
        let p = converter([command, id]), pipe = Pipe()
        p.standardOutput = pipe
        p.standardError = pipe
        logs[id] = ""
        failed.remove(id)
        pipe.fileHandleForReading.readabilityHandler = { handle in
            let data = handle.availableData
            if data.isEmpty { handle.readabilityHandler = nil; return }
            let text = String(decoding: data, as: UTF8.self)
            DispatchQueue.main.async { self.read(text, id) }
        }
        p.terminationHandler = { p in
            let status = p.terminationStatus
            DispatchQueue.main.async { self.processes[id] = nil; onEnd(status) }
        }
        do { try p.run(); processes[id] = p } catch { self.error = error.localizedDescription; onEnd(-1) }
    }

    private func read(_ text: String, _ id: String) {
        for line in text.split(separator: "\n", omittingEmptySubsequences: true) {
            if line.hasPrefix("STEP ") {
                let words = line.dropFirst(5).split(separator: " ", maxSplits: 1)
                if words.count == 2 { jobs[id] = Job(step: String(words[1]), number: Int(words[0].prefix(1)) ?? 0) }
            } else if line.hasPrefix("PROGRESS ") {
                let n = line.split(separator: " ").dropFirst().compactMap { Double($0) }
                if n.count == 2, n[1] > 0 { jobs[id]?.progress = min(1, n[0] / n[1]) }
                continue
            }
            logs[id, default: ""] += line + "\n"
        }
        if let log = logs[id], log.count > 60_000 { logs[id] = String(log.suffix(40_000)) }
    }

    func convert(_ id: String) {
        jobs[id] = Job()
        start("convert", id) { status in
            let cancelled = self.jobs[id]?.step == "Cancelling"
            self.jobs[id] = nil
            if status != 0 && !cancelled { self.failed.insert(id) }
            Task { await self.refresh() }
        }
    }

    func play(_ id: String) {
        running.insert(id)
        start("play", id) { _ in
            self.running.remove(id)
            Task { await self.refresh() }
        }
    }

    func stop(_ id: String) {
        if jobs[id] != nil { jobs[id]?.step = "Cancelling" }
        processes[id]?.terminate()
    }

    func stopAll() { processes.values.forEach { $0.terminate() } }
}

// MARK: - Look

enum Theme {
    static let back = Color(red: 0.07, green: 0.08, blue: 0.11)
    static let side = Color(red: 0.05, green: 0.06, blue: 0.08)
    static let card = Color(red: 0.12, green: 0.14, blue: 0.19)
    static let accent = Color(red: 0.36, green: 0.63, blue: 1.0)
    static let go = Color(red: 0.30, green: 0.76, blue: 0.40)
    static let dim = Color.white.opacity(0.55)
}

func bytes(_ n: Int64) -> String { ByteCountFormatter.string(fromByteCount: n, countStyle: .file) }

func graphicsName(_ g: Game) -> String {
    switch g.graphics {
    case "dxvk": "DXVK"
    case "dxmt": "DXMT"
    case "mullion": "Mullion"
    case "vkd3d": "vkd3d"
    case "none": "OpenGL / Vulkan"
    default:
        g.apis.contains("d3d12") ? "Direct3D 12" : g.apis.contains("d3d11") || g.apis.contains("dxgi") ? "Direct3D 11" :
        g.apis.contains("d3d9") ? "Direct3D 9" : g.apis.contains("opengl32") ? "OpenGL" :
        g.apis.contains("vulkan-1") ? "Vulkan" : "Automatic"
    }
}

/// The game's chosen picture, or one made from its icon and a colour of its own.
struct Cover: View {
    let game: Game

    private var colors: [Color] {
        let seed = game.id.unicodeScalars.reduce(UInt32(5381)) { $0 &* 33 &+ $1.value }
        let hue = Double(seed % 360) / 360
        return [Color(hue: hue, saturation: 0.55, brightness: 0.55), Color(hue: hue, saturation: 0.70, brightness: 0.20)]
    }

    var body: some View {
        GeometryReader { box in
            if let picture = NSImage(contentsOfFile: game.cover) {
                Image(nsImage: picture).resizable().scaledToFill()
                    .frame(width: box.size.width, height: box.size.height).clipped()
            } else {
                ZStack {
                    LinearGradient(colors: colors, startPoint: .topLeading, endPoint: .bottomTrailing)
                    if let icon = NSImage(contentsOfFile: game.icon) {
                        Image(nsImage: icon).resizable().interpolation(.high).scaledToFit()
                            .frame(width: min(box.size.width, box.size.height) * 0.5)
                            .shadow(color: .black.opacity(0.4), radius: 8, y: 4)
                    } else {
                        Text(game.name.prefix(1).uppercased())
                            .font(.system(size: min(box.size.width, box.size.height) * 0.45, weight: .heavy, design: .rounded))
                            .foregroundStyle(.white.opacity(0.9))
                    }
                }
            }
        }
    }
}

struct Badge: View {
    let text: String
    let color: Color
    var body: some View {
        Text(text).font(.caption2.weight(.bold)).padding(.horizontal, 7).padding(.vertical, 3)
            .background(color.opacity(0.95), in: Capsule()).foregroundStyle(.black)
    }
}

struct Tile: View {
    @EnvironmentObject var library: Library
    let game: Game
    @State private var over = false

    var body: some View {
        VStack(alignment: .leading, spacing: 8) {
            Cover(game: game)
                .aspectRatio(3 / 4, contentMode: .fit)
                .overlay(alignment: .topTrailing) {
                    if game.favorite { Image(systemName: "star.fill").foregroundStyle(.yellow).padding(8).shadow(radius: 3) }
                }
                .overlay(alignment: .bottomLeading) { badge.padding(8) }
                .overlay(alignment: .bottomTrailing) {
                    if over && game.converted && !library.running.contains(game.id) {
                        Button { library.play(game.id) } label: {
                            Image(systemName: "play.fill").font(.title3).foregroundStyle(.white)
                                .frame(width: 40, height: 40).background(Theme.go, in: Circle())
                        }.buttonStyle(.plain).padding(8).accessibilityLabel("Play \(game.name)")
                    }
                }
                .clipShape(RoundedRectangle(cornerRadius: 10))
                .overlay(RoundedRectangle(cornerRadius: 10).stroke(over ? Theme.accent : .white.opacity(0.08), lineWidth: over ? 2 : 1))
                .scaleEffect(over ? 1.03 : 1)
                .shadow(color: .black.opacity(over ? 0.55 : 0.3), radius: over ? 14 : 6, y: 6)
            Text(game.name).font(.callout.weight(.medium)).lineLimit(1)
        }
        .contentShape(Rectangle())
        .onHover { over = $0 }
        .animation(.easeOut(duration: 0.15), value: over)
        .onTapGesture { library.opened = game.id }
        .accessibilityAddTraits(.isButton)
        .accessibilityLabel(game.name)
        .accessibilityAction { library.opened = game.id }
        .contextMenu { GameMenu(game: game) }
    }

    @ViewBuilder private var badge: some View {
        if let job = library.jobs[game.id] {
            Badge(text: job.progress.map { "CONVERTING \(Int($0 * 100))%" } ?? "CONVERTING", color: Theme.accent)
        } else if library.running.contains(game.id) {
            Badge(text: "RUNNING", color: Theme.go)
        } else if game.missing {
            Badge(text: "FILES MISSING", color: .orange)
        } else if !game.converted {
            Badge(text: "NOT CONVERTED", color: .white)
        }
    }
}

struct GameMenu: View {
    @EnvironmentObject var library: Library
    let game: Game

    var body: some View {
        Button(game.favorite ? "Remove from Favorites" : "Add to Favorites") {
            library.perform(["set", game.id, game.favorite ? "--no-favorite" : "--favorite"])
        }
        Button("Choose Cover Picture…") { library.chooseCover(game.id) }
        if !game.cover.isEmpty { Button("Use Default Cover") { library.perform(["set", game.id, "--cover", "none"]) } }
        Button("Show Game Files") { NSWorkspace.shared.activateFileViewerSelecting([URL(fileURLWithPath: game.exe)]) }
        Divider()
        Button("Free Up Space") { library.perform(["clean", game.id]) }.disabled(game.cache == 0 || library.jobs[game.id] != nil)
    }
}

// MARK: - Library screen

struct Sidebar: View {
    @EnvironmentObject var library: Library

    var body: some View {
        VStack(alignment: .leading, spacing: 4) {
            Text("WINTOMAC").font(.system(size: 17, weight: .heavy, design: .rounded)).kerning(2)
                .padding(.horizontal, 10).padding(.bottom, 14)
            HStack {
                Image(systemName: "magnifyingglass").foregroundStyle(Theme.dim)
                TextField("Search", text: $library.search).textFieldStyle(.plain)
            }
            .padding(8).background(Theme.card, in: RoundedRectangle(cornerRadius: 8)).padding(.bottom, 10)

            ForEach(Shelf.allCases) { shelf in
                Button { library.shelf = shelf; library.opened = nil } label: {
                    HStack {
                        Image(systemName: shelf.symbol).frame(width: 20)
                        Text(shelf.rawValue)
                        Spacer()
                        Text("\(library.games.filter(shelf.holds).count)").foregroundStyle(Theme.dim).font(.caption)
                    }
                    .padding(.horizontal, 10).padding(.vertical, 7)
                    .background(library.shelf == shelf ? Theme.accent.opacity(0.22) : .clear, in: RoundedRectangle(cornerRadius: 8))
                    .contentShape(Rectangle())
                }.buttonStyle(.plain)
            }
            Spacer()
            Button { library.chooseGame() } label: {
                Label("Add a Game", systemImage: "plus").frame(maxWidth: .infinity).padding(.vertical, 6)
            }
            .buttonStyle(.borderedProminent).tint(Theme.accent)
        }
        .padding(14).padding(.top, 26).frame(width: 220).background(Theme.side)
    }
}

struct Grid: View {
    @EnvironmentObject var library: Library
    private let columns = [GridItem(.adaptive(minimum: 150, maximum: 190), spacing: 22, alignment: .top)]

    var body: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 20) {
                HStack {
                    Text(library.shelf.rawValue).font(.title.bold())
                    Spacer()
                    Picker("Sort by", selection: $library.order) {
                        ForEach(Order.allCases) { Text($0.rawValue).tag($0) }
                    }.fixedSize()
                }
                if library.games.isEmpty {
                    empty
                } else if library.shown.isEmpty {
                    Text("Nothing here yet.").foregroundStyle(Theme.dim).padding(.top, 40)
                } else {
                    LazyVGrid(columns: columns, alignment: .leading, spacing: 26) {
                        ForEach(library.shown) { Tile(game: $0) }
                    }
                }
            }
            .padding(28).frame(maxWidth: .infinity, alignment: .leading)
        }
    }

    private var empty: some View {
        VStack(spacing: 14) {
            Image(systemName: "gamecontroller.fill").font(.system(size: 54)).foregroundStyle(Theme.accent)
            Text("Your library is empty").font(.title2.bold())
            Text("Drop a game's folder or .exe file here, or add it with the button.").foregroundStyle(Theme.dim)
            Button("Add a Game…") { library.chooseGame() }.buttonStyle(.borderedProminent).controlSize(.large)
            Text("64-bit Windows games only. Games protected by DRM or anti-cheat will not run.")
                .font(.caption).foregroundStyle(Theme.dim)
        }
        .frame(maxWidth: .infinity).padding(.top, 90)
    }
}

// MARK: - Game page

struct BigButton: View {
    let title: String
    let symbol: String
    let color: Color
    let action: () -> Void
    var body: some View {
        Button(action: action) {
            Label(title, systemImage: symbol).font(.title3.bold()).frame(minWidth: 160).padding(.vertical, 11)
                .background(color, in: RoundedRectangle(cornerRadius: 8)).foregroundStyle(.white)
                .contentShape(Rectangle())
        }.buttonStyle(.plain)
    }
}

struct Stat: View {
    let title: String
    let value: String
    var body: some View {
        VStack(alignment: .leading, spacing: 3) {
            Text(title.uppercased()).font(.caption2.weight(.semibold)).foregroundStyle(Theme.dim)
            Text(value).font(.callout)
        }
    }
}

struct Page: View {
    @EnvironmentObject var library: Library
    let game: Game
    @State private var settings = false
    @State private var confirmRemove = false
    @State private var details = false

    private var job: Job? { library.jobs[game.id] }
    private var running: Bool { library.running.contains(game.id) }

    var body: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 0) {
                hero
                VStack(alignment: .leading, spacing: 22) {
                    actions
                    HStack(alignment: .top, spacing: 44) {
                        Stat(title: "Last played", value: game.played == 0 ? "Never" :
                            Date(timeIntervalSince1970: TimeInterval(game.played)).formatted(date: .abbreviated, time: .shortened))
                        Stat(title: "Graphics", value: graphicsName(game))
                        Stat(title: "Space used", value: bytes(game.size))
                    }
                    notes
                    DisclosureGroup("Technical details", isExpanded: $details) {
                        VStack(alignment: .leading, spacing: 10) {
                            Text(game.exe).font(.caption).foregroundStyle(Theme.dim).textSelection(.enabled)
                            ScrollView {
                                Text(library.logs[game.id].flatMap { $0.isEmpty ? nil : $0 } ?? "Nothing to show yet.")
                                    .font(.system(.caption, design: .monospaced)).textSelection(.enabled)
                                    .frame(maxWidth: .infinity, alignment: .leading).padding(10)
                            }
                            .frame(height: 220).defaultScrollAnchor(.bottom)
                            .background(.black.opacity(0.35), in: RoundedRectangle(cornerRadius: 8))
                        }.padding(.top, 8)
                    }.foregroundStyle(Theme.dim)
                }
                .padding(28)
            }
        }
        .onChange(of: library.failed.contains(game.id)) { _, failed in if failed { details = true } }
        .sheet(isPresented: $settings) { Settings(game: game) }
        .confirmationDialog("Remove \(game.name) from your library?", isPresented: $confirmRemove) {
            Button("Remove", role: .destructive) { library.perform(["remove", game.id]); library.opened = nil }
        } message: {
            Text("The converted copy is deleted. The original game files stay where they are.")
        }
    }

    private var hero: some View {
        ZStack(alignment: .bottomLeading) {
            Cover(game: game).frame(height: 250).blur(radius: game.cover.isEmpty ? 0 : 24).clipped()
                .opacity(0.85)
            LinearGradient(colors: [.clear, Theme.back], startPoint: .top, endPoint: .bottom)
            HStack(alignment: .bottom, spacing: 18) {
                Cover(game: game).frame(width: 96, height: 128).clipShape(RoundedRectangle(cornerRadius: 8))
                    .shadow(radius: 10, y: 5)
                Text(game.name).font(.system(size: 36, weight: .heavy)).lineLimit(2).shadow(radius: 6)
            }.padding(28)
        }
        .frame(height: 250).clipped()
        .overlay(alignment: .topLeading) {
            Button { library.opened = nil } label: {
                Label("Library", systemImage: "chevron.left").padding(.horizontal, 12).padding(.vertical, 7)
                    .background(.black.opacity(0.45), in: Capsule()).contentShape(Capsule())
            }.buttonStyle(.plain).padding(16).keyboardShortcut(.cancelAction)
        }
    }

    private var actions: some View {
        HStack(spacing: 14) {
            if let job {
                BigButton(title: "Cancel", symbol: "xmark", color: Color.gray.opacity(0.45)) { library.stop(game.id) }
                VStack(alignment: .leading, spacing: 6) {
                    Text(job.number > 0 ? "Step \(job.number) of 3: \(job.step)" : job.step).font(.callout.weight(.medium))
                    if let p = job.progress { ProgressView(value: p).tint(Theme.accent) }
                    else { ProgressView().progressViewStyle(.linear).tint(Theme.accent) }
                }.frame(maxWidth: 420)
            } else if running {
                BigButton(title: "Stop", symbol: "stop.fill", color: Color.red.opacity(0.75)) { library.stop(game.id) }
                Text("Running").foregroundStyle(Theme.go)
            } else if game.converted {
                BigButton(title: "Play", symbol: "play.fill", color: Theme.go) { library.play(game.id) }.disabled(game.missing)
            } else {
                BigButton(title: "Convert", symbol: "wand.and.stars", color: Theme.accent) { library.convert(game.id) }
                    .disabled(game.missing)
            }
            Spacer()
            icon(game.favorite ? "star.fill" : "star", "Favorite") {
                library.perform(["set", game.id, game.favorite ? "--no-favorite" : "--favorite"])
            }
            icon("gearshape.fill", "Settings") { settings = true }
            Menu {
                GameMenu(game: game)
                Button("Convert Again") { library.convert(game.id) }.disabled(job != nil || running || game.missing)
                Button("Remove from Library…", role: .destructive) { confirmRemove = true }.disabled(job != nil || running)
            } label: { Image(systemName: "ellipsis.circle").font(.title2) }
            .menuStyle(.borderlessButton).fixedSize().accessibilityLabel("More")
        }
    }

    private func icon(_ symbol: String, _ label: String, _ action: @escaping () -> Void) -> some View {
        Button(action: action) {
            Image(systemName: symbol).font(.title3).frame(width: 40, height: 40)
                .background(Theme.card, in: RoundedRectangle(cornerRadius: 8))
        }.buttonStyle(.plain).help(label).accessibilityLabel(label)
    }

    @ViewBuilder private var notes: some View {
        if game.missing {
            note("The game's files are no longer where they were. Move them back, or remove the game and add it again.", .orange)
        } else if library.failed.contains(game.id) {
            note("Converting did not finish. The technical details below say why.", .orange)
        } else if job != nil {
            note("Converting happens once. A large game can take a long time; you can keep using your Mac.", Theme.accent)
        } else if !game.converted {
            note("Press Convert once to make a Mac version of this game. Then it is ready to play.", Theme.accent)
        }
    }

    private func note(_ text: String, _ color: Color) -> some View {
        Label(text, systemImage: "info.circle.fill").font(.callout).padding(12)
            .frame(maxWidth: .infinity, alignment: .leading)
            .background(color.opacity(0.16), in: RoundedRectangle(cornerRadius: 8))
    }
}

struct Settings: View {
    @EnvironmentObject var library: Library
    @Environment(\.dismiss) private var dismiss
    let game: Game
    @State private var name = ""
    @State private var graphics = "auto"
    @State private var args = ""

    var body: some View {
        VStack(alignment: .leading, spacing: 16) {
            Text("Settings").font(.title2.bold())
            Form {
                TextField("Name", text: $name)
                Picker("Graphics", selection: $graphics) {
                    Text("Automatic (recommended)").tag("auto")
                    Text("DXVK: Direct3D 9 to 11").tag("dxvk")
                    Text("DXMT: Direct3D 11 on Metal").tag("dxmt")
                    Text("Mullion: Direct3D 12 on Metal").tag("mullion")
                    Text("vkd3d: Direct3D 12 on Vulkan").tag("vkd3d")
                    Text("No Direct3D: OpenGL or Vulkan").tag("none")
                }
                TextField("Launch options", text: $args)
            }
            if game.converted && graphics != game.graphics {
                Text("Convert the game again for the new graphics choice to take effect.").font(.caption).foregroundStyle(.orange)
            }
            HStack {
                Spacer()
                Button("Cancel") { dismiss() }.keyboardShortcut(.cancelAction)
                Button("Save") {
                    library.perform(["set", game.id, "--name", name, "--graphics", graphics, "--args=" + args])
                    dismiss()
                }.keyboardShortcut(.defaultAction).disabled(name.trimmingCharacters(in: .whitespaces).isEmpty)
            }
        }
        .padding(22).frame(width: 440)
        .onAppear { name = game.name; graphics = game.graphics; args = game.args }
    }
}

// MARK: - App

struct Content: View {
    @EnvironmentObject var library: Library

    var body: some View {
        HStack(spacing: 0) {
            Sidebar()
            Group {
                if let game = library.games.first(where: { $0.id == library.opened }) {
                    Page(game: game).id(game.id)
                } else {
                    Grid()
                }
            }
            .frame(maxWidth: .infinity, maxHeight: .infinity).background(Theme.back)
        }
        .ignoresSafeArea()
        .preferredColorScheme(.dark)
        .dropDestination(for: URL.self) { urls, _ in
            urls.forEach { library.add($0) }
            return !urls.isEmpty
        }
        .alert("Wintomac", isPresented: Binding(get: { library.error != nil }, set: { if !$0 { library.error = nil } })) {
            Button("OK") {}
        } message: {
            Text(library.error ?? "")
        }
        .task { await library.refresh() }
        .onReceive(NotificationCenter.default.publisher(for: NSApplication.didBecomeActiveNotification)) { _ in
            Task { await library.refresh() }
        }
    }
}

final class AppDelegate: NSObject, NSApplicationDelegate {
    var onQuit: () -> Void = {}
    func applicationWillTerminate(_ notification: Notification) { onQuit() }
    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool { true }
}

@main
struct WintomacApp: App {
    @NSApplicationDelegateAdaptor(AppDelegate.self) private var delegate
    @StateObject private var library = Library()

    var body: some Scene {
        Window("Wintomac", id: "main") {
            Content().environmentObject(library).frame(minWidth: 860, minHeight: 600)
                .onAppear { delegate.onQuit = { MainActor.assumeIsolated { library.stopAll() } } }
        }
        .windowStyle(.hiddenTitleBar)
        .defaultSize(width: 1100, height: 720)
        .commands {
            CommandGroup(replacing: .newItem) {
                Button("Add Game…") { library.chooseGame() }.keyboardShortcut("o")
            }
        }
    }
}
