// Wintomac: a library for Windows games converted to Mac programs. Everything it does goes through
// tools/convert.py (the "wintomac" command). Built by tools/build_app.sh (make app).
import AppKit
import GameController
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

/// One press on the keyboard or a game controller.
enum Press { case left, right, up, down, confirm, back, details, favorite, all, previousShelf, nextShelf }

/// The tile after the last game in the home row.
let addTile = "+add"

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
    @Published var order = Order.played
    @Published var selected: String?        // the highlighted tile
    @Published var showAll = false          // the grid of everything, instead of the home row
    var columns = 1                         // of that grid, for up and down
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

    var row: [String] { shown.map(\.id) + [addTile] }
    var current: String { selected.flatMap { row.contains($0) ? $0 : nil } ?? row[0] }
    var currentGame: Game? { shown.first { $0.id == current } }

    func move(_ by: Int) {
        let i = row.firstIndex(of: current) ?? 0
        selected = row[min(max(i + by, 0), row.count - 1)]
    }

    /// Play, convert or add: what confirming the highlighted tile does.
    func activate() {
        guard let game = currentGame else { chooseGame(); return }
        if running.contains(game.id) || jobs[game.id] != nil || game.missing { opened = game.id }
        else if game.converted { play(game.id) }
        else { convert(game.id) }
    }

    func press(_ press: Press) {
        if opened != nil {
            if press == .back { opened = nil }
            if press == .confirm, let game = games.first(where: { $0.id == opened }), jobs[game.id] == nil,
               !running.contains(game.id), !game.missing {
                game.converted ? play(game.id) : convert(game.id)
            }
            return
        }
        switch press {
        case .left: move(-1)
        case .right: move(1)
        case .up: if showAll { move(-columns) }
        case .down: if showAll { move(columns) }
        case .confirm: showAll && currentGame != nil ? (opened = current) : activate()
        case .back: showAll = false
        case .details: if let g = currentGame { opened = g.id }
        case .favorite: if let g = currentGame { perform(["set", g.id, g.favorite ? "--no-favorite" : "--favorite"]) }
        case .all: showAll.toggle()
        case .previousShelf, .nextShelf:
            let all = Shelf.allCases, i = all.firstIndex(of: shelf)!
            shelf = all[(i + (press == .nextShelf ? 1 : all.count - 1)) % all.count]
        }
    }

    private var listening = false

    /// Arrow keys and controllers drive the same actions.
    func listen() {
        if listening { return }
        listening = true
        NSEvent.addLocalMonitorForEvents(matching: .keyDown) { [weak self] event in
            guard let self else { return event }
            return MainActor.assumeIsolated { self.key(event) } ? nil : event
        }
        NotificationCenter.default.addObserver(forName: .GCControllerDidConnect, object: nil, queue: .main) { [weak self] note in
            let controller = note.object as? GCController
            MainActor.assumeIsolated { if let controller { self?.attach(controller) } }
        }
        GCController.controllers().forEach(attach)
    }

    private func key(_ event: NSEvent) -> Bool {
        // Not while typing, in a sheet or dialog, or with a command key held.
        guard let window = event.window, window.attachedSheet == nil, window.sheetParent == nil, NSApp.modalWindow == nil,
              !(window.firstResponder is NSText), error == nil,
              event.modifierFlags.intersection([.command, .control, .option]).isEmpty else { return false }
        let codes: [UInt16: Press] = [123: .left, 124: .right, 125: .down, 126: .up, 36: .confirm, 76: .confirm, 53: .back]
        let letters: [String: Press] = ["i": .details, "f": .favorite, "g": .all, "[": .previousShelf, "]": .nextShelf]
        guard let press = codes[event.keyCode] ?? letters[event.charactersIgnoringModifiers?.lowercased() ?? ""]
        else { return false }
        self.press(press)
        return true
    }

    private func attach(_ controller: GCController) {
        guard let pad = controller.extendedGamepad else { return }
        let map: [(GCControllerButtonInput, Press)] = [
            (pad.dpad.left, .left), (pad.dpad.right, .right), (pad.dpad.up, .up), (pad.dpad.down, .down),
            (pad.leftThumbstick.left, .left), (pad.leftThumbstick.right, .right),
            (pad.leftThumbstick.up, .up), (pad.leftThumbstick.down, .down),
            (pad.buttonA, .confirm), (pad.buttonB, .back), (pad.buttonX, .details), (pad.buttonY, .favorite),
            (pad.buttonMenu, .all), (pad.leftShoulder, .previousShelf), (pad.rightShoulder, .nextShelf)]
        for (button, press) in map {
            button.pressedChangedHandler = { [weak self] _, _, down in
                if down { DispatchQueue.main.async { if NSApp.isActive { self?.press(press) } } }
            }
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

struct StateBadge: View {
    @EnvironmentObject var library: Library
    let game: Game

    var body: some View {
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

struct Tile: View {
    @EnvironmentObject var library: Library
    let game: Game
    let chosen: Bool

    var body: some View {
        VStack(alignment: .leading, spacing: 10) {
            Cover(game: game)
                .aspectRatio(1, contentMode: .fit)
                .overlay(alignment: .topTrailing) {
                    if game.favorite { Image(systemName: "star.fill").foregroundStyle(.yellow).padding(8).shadow(radius: 3) }
                }
                .overlay(alignment: .bottomLeading) { StateBadge(game: game).padding(8) }
                .clipShape(RoundedRectangle(cornerRadius: 14, style: .continuous))
                .overlay(RoundedRectangle(cornerRadius: 18, style: .continuous).stroke(.white, lineWidth: 3).padding(-5)
                    .opacity(chosen ? 1 : 0))
                .scaleEffect(chosen ? 1.05 : 1)
                .shadow(color: .black.opacity(0.4), radius: chosen ? 16 : 8, y: 8)
            Text(game.name).font(.callout.weight(chosen ? .bold : .medium)).lineLimit(1)
        }
        .contentShape(Rectangle())
        .onHover { if $0 { library.selected = game.id } }
        .animation(.easeOut(duration: 0.15), value: chosen)
        .onTapGesture { library.opened = game.id }
        .accessibilityAddTraits(.isButton)
        .accessibilityLabel(game.name)
        .accessibilityAction { library.opened = game.id }
        .contextMenu { GameMenu(game: game) }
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

// MARK: - Home and All Games

/// The whole window takes on the colours of the highlighted game.
struct Backdrop: View {
    let game: Game?
    var body: some View {
        ZStack {
            Theme.back.onTapGesture { leaveTextFields() }
            if let game {
                Cover(game: game).blur(radius: 90).opacity(0.75).id(game.id).transition(.opacity).allowsHitTesting(false)
            }
            LinearGradient(colors: [.black.opacity(0.25), .black.opacity(0.35), .black.opacity(0.85)],
                           startPoint: .top, endPoint: .bottom).allowsHitTesting(false)
        }
        .animation(.easeInOut(duration: 0.45), value: game?.id)
    }
}

/// Gives the keyboard back to the game selection.
@MainActor func leaveTextFields() {
    NSApp.windows.forEach { if $0.attachedSheet == nil && $0.sheetParent == nil { $0.makeFirstResponder(nil) } }
}

struct TopBar: View {
    @EnvironmentObject var library: Library
    @FocusState private var searching: Bool

    var body: some View {
        HStack(spacing: 26) {
            ForEach(Shelf.allCases) { shelf in
                Button { library.shelf = shelf } label: {
                    VStack(spacing: 5) {
                        Text(shelf.rawValue).font(.system(size: 15, weight: library.shelf == shelf ? .bold : .medium))
                            .foregroundStyle(library.shelf == shelf ? .white : Theme.dim)
                        Capsule().fill(library.shelf == shelf ? .white : .clear).frame(height: 3)
                    }.fixedSize().contentShape(Rectangle())
                }.buttonStyle(.plain)
            }
            Spacer(minLength: 12)
            HStack {
                Image(systemName: "magnifyingglass").foregroundStyle(Theme.dim)
                TextField("Search", text: $library.search).textFieldStyle(.plain).focused($searching)
                    .onSubmit { searching = false; leaveTextFields() }
                    .onExitCommand { library.search = ""; searching = false; leaveTextFields() }
            }
            .padding(.horizontal, 12).padding(.vertical, 7).frame(maxWidth: 190)
            .background(.white.opacity(0.1), in: Capsule())
            TimelineView(.everyMinute) { time in
                Text(time.date, format: .dateTime.hour().minute()).font(.system(size: 17, weight: .medium)).fixedSize()
            }
        }
        .padding(.horizontal, 40).padding(.top, 40)
        // The system focuses the first text field of a new screen; the arrow keys belong to the games.
        .onAppear { DispatchQueue.main.async { searching = false; leaveTextFields() } }
    }
}

/// A round button of the bottom dock.
struct Dock: View {
    let title: String
    let symbol: String
    let action: () -> Void
    @State private var over = false

    var body: some View {
        Button(action: action) {
            VStack(spacing: 6) {
                Image(systemName: symbol).font(.system(size: 19, weight: .semibold)).frame(width: 52, height: 52)
                    .background(.white.opacity(over ? 0.95 : 0.12), in: Circle())
                    .foregroundStyle(over ? .black : .white)
                    .scaleEffect(over ? 1.1 : 1)
                Text(title).font(.caption2.weight(.semibold)).foregroundStyle(over ? .white : Theme.dim)
            }.frame(width: 76).contentShape(Rectangle())
        }
        .buttonStyle(.plain).onHover { over = $0 }.animation(.easeOut(duration: 0.12), value: over)
    }
}

struct Hint: View {
    let key: String
    let text: String
    var body: some View {
        HStack(spacing: 6) {
            Text(key).font(.caption.weight(.bold)).padding(.horizontal, 7).padding(.vertical, 2)
                .background(.white.opacity(0.18), in: RoundedRectangle(cornerRadius: 5))
            Text(text).font(.caption).foregroundStyle(Theme.dim)
        }
    }
}

struct RowTile: View {
    @EnvironmentObject var library: Library
    let id: String
    let chosen: Bool
    private var size: CGFloat { chosen ? 232 : 150 }

    var body: some View {
        Group {
            if let game = library.games.first(where: { $0.id == id }) {
                Cover(game: game).overlay(alignment: .bottomLeading) { StateBadge(game: game).padding(8) }
                    .contextMenu { GameMenu(game: game) }
                    .accessibilityLabel(game.name)
            } else {
                ZStack {
                    Color.white.opacity(0.1)
                    Image(systemName: "plus").font(.system(size: 40, weight: .light))
                }.accessibilityLabel("Add a game")
            }
        }
        .frame(width: size, height: size)
        .clipShape(RoundedRectangle(cornerRadius: 18, style: .continuous))
        .overlay(RoundedRectangle(cornerRadius: 22, style: .continuous).stroke(.white, lineWidth: 3).padding(-6)
            .opacity(chosen ? 1 : 0))
        .shadow(color: .white.opacity(chosen ? 0.25 : 0), radius: 24)
        .shadow(color: .black.opacity(0.45), radius: 12, y: 10)
        .contentShape(Rectangle())
        .onTapGesture {
            if id == addTile { library.selected = id; library.chooseGame() }
            else if chosen { library.opened = id }
            else { library.selected = id }
        }
        .accessibilityAddTraits(.isButton)
        .accessibilityAction { if id == addTile { library.chooseGame() } else { library.selected = id } }
    }
}

struct Home: View {
    @EnvironmentObject var library: Library

    var body: some View {
        VStack(spacing: 0) {
            TopBar()
            Spacer(minLength: 16)
            ScrollViewReader { scroll in
                ScrollView(.horizontal, showsIndicators: false) {
                    HStack(alignment: .center, spacing: 26) {
                        ForEach(library.row, id: \.self) { RowTile(id: $0, chosen: $0 == library.current).id($0) }
                    }
                    .frame(height: 310)
                }
                .contentMargins(.horizontal, 48, for: .scrollContent)   // margins, so the ends come to rest inside them
                .onChange(of: library.current) { _, id in
                    DispatchQueue.main.async {   // after the tiles have their new sizes
                        withAnimation { scroll.scrollTo(id, anchor: id == library.row.first ? .leading : .center) }
                    }
                }
            }
            .animation(.spring(response: 0.32, dampingFraction: 0.8), value: library.current)
            details.padding(.horizontal, 48).padding(.top, 14).frame(height: 150, alignment: .top)
            Spacer(minLength: 16)
            dock
            HStack(spacing: 18) {
                Hint(key: "◀ ▶", text: "Choose")
                Hint(key: "⏎", text: "Select")
                Hint(key: "I", text: "Details")
                Hint(key: "F", text: "Favorite")
                Hint(key: "G", text: "All Games")
                Hint(key: "[ ]", text: "Shelf")
                Spacer()
            }.padding(.horizontal, 40).padding(.vertical, 16)
        }
    }

    @ViewBuilder private var details: some View {
        if let game = library.currentGame {
            VStack(alignment: .leading, spacing: 10) {
                Text(game.name).font(.system(size: 34, weight: .bold)).lineLimit(1)
                Text(summary(game)).font(.callout).foregroundStyle(.white.opacity(0.7))
                HStack(spacing: 14) {
                    if let job = library.jobs[game.id] {
                        Pill(title: "Cancel", symbol: "xmark", solid: false) { library.stop(game.id) }
                        VStack(alignment: .leading, spacing: 5) {
                            Text(job.number > 0 ? "Step \(job.number) of 3: \(job.step)" : job.step).font(.callout)
                            if let p = job.progress { ProgressView(value: p).tint(.white) }
                            else { ProgressView().progressViewStyle(.linear).tint(.white) }
                        }.frame(maxWidth: 340)
                    } else if library.running.contains(game.id) {
                        Pill(title: "Stop", symbol: "stop.fill", solid: true) { library.stop(game.id) }
                    } else if game.converted {
                        Pill(title: "Play", symbol: "play.fill", solid: true) { library.play(game.id) }.disabled(game.missing)
                    } else {
                        Pill(title: "Convert", symbol: "wand.and.stars", solid: true) { library.convert(game.id) }
                            .disabled(game.missing)
                    }
                    Pill(title: "Details", symbol: "ellipsis", solid: false) { library.opened = game.id }
                }
            }.frame(maxWidth: .infinity, alignment: .leading)
        } else {
            VStack(alignment: .leading, spacing: 10) {
                Text("Add a Game").font(.system(size: 34, weight: .bold))
                Text("Choose a 64-bit Windows game's folder or .exe, or drop it on this window.")
                    .foregroundStyle(.white.opacity(0.7))
                Pill(title: "Choose…", symbol: "plus", solid: true) { library.chooseGame() }
            }.frame(maxWidth: .infinity, alignment: .leading)
        }
    }

    private func summary(_ game: Game) -> String {
        let state = game.missing ? "Files missing" : library.failed.contains(game.id) ? "Converting did not finish" :
            game.converted ? "Ready to play" : "Needs converting once"
        let played = game.played == 0 ? "Never played" : "Last played " +
            Date(timeIntervalSince1970: TimeInterval(game.played)).formatted(date: .abbreviated, time: .omitted)
        return [state, graphicsName(game), played].joined(separator: "   •   ")
    }

    private var dock: some View {
        HStack(spacing: 14) {
            Dock(title: "All Games", symbol: "square.grid.3x3.fill") { library.showAll = true }
            Dock(title: "Add Game", symbol: "plus") { library.chooseGame() }
            Dock(title: "Folder", symbol: "folder.fill") {
                let path = library.currentGame?.exe
                if let path { NSWorkspace.shared.activateFileViewerSelecting([URL(fileURLWithPath: path)]) }
            }.disabled(library.currentGame == nil)
            Dock(title: "Details", symbol: "gearshape.fill") { if let g = library.currentGame { library.opened = g.id } }
                .disabled(library.currentGame == nil)
            Dock(title: "Full Screen", symbol: "arrow.up.left.and.arrow.down.right") { NSApp.keyWindow?.toggleFullScreen(nil) }
        }
    }
}

struct Pill: View {
    let title: String
    let symbol: String
    let solid: Bool
    let action: () -> Void
    var body: some View {
        Button(action: action) {
            Label(title, systemImage: symbol).font(.system(size: 16, weight: .bold)).fixedSize()
                .padding(.horizontal, 26).padding(.vertical, 11)
                .background(solid ? .white : .white.opacity(0.14), in: Capsule())
                .foregroundStyle(solid ? .black : .white)
                .contentShape(Capsule())
        }.buttonStyle(.plain)
    }
}

struct Grid: View {
    @EnvironmentObject var library: Library
    private let tile: CGFloat = 168, gap: CGFloat = 24

    var body: some View {
        VStack(spacing: 0) {
            TopBar()
            HStack {
                Pill(title: "Home", symbol: "chevron.left", solid: false) { library.showAll = false }
                Spacer()
                Picker("Sort by", selection: $library.order) {
                    ForEach(Order.allCases) { Text($0.rawValue).tag($0) }
                }.fixedSize()
            }.padding(.horizontal, 40).padding(.top, 18)
            GeometryReader { box in
                let count = max(1, Int((box.size.width - 80 + gap) / (tile + gap)))
                ScrollViewReader { scroll in
                    ScrollView {
                        LazyVGrid(columns: Array(repeating: GridItem(.fixed(tile), spacing: gap), count: count),
                                  alignment: .leading, spacing: 30) {
                            ForEach(library.shown) { Tile(game: $0, chosen: $0.id == library.current).id($0.id) }
                        }
                        .padding(40).frame(maxWidth: .infinity, alignment: .leading)
                    }
                    .onChange(of: library.current) { _, id in scroll.scrollTo(id) }
                }
                .onAppear { library.columns = count }
                .onChange(of: count) { _, n in library.columns = n }
            }
        }
    }
}

// MARK: - Game page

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
                .padding(40).padding(.top, -20)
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
        VStack(alignment: .leading, spacing: 22) {
            Pill(title: "Back", symbol: "chevron.left", solid: false) { library.opened = nil }
            HStack(alignment: .bottom, spacing: 22) {
                Cover(game: game).frame(width: 150, height: 150)
                    .clipShape(RoundedRectangle(cornerRadius: 18, style: .continuous)).shadow(radius: 14, y: 8)
                Text(game.name).font(.system(size: 40, weight: .bold)).lineLimit(2)
            }
        }
        .padding(.horizontal, 40).padding(.top, 44).padding(.bottom, 8)
    }

    private var actions: some View {
        HStack(spacing: 14) {
            if let job {
                Pill(title: "Cancel", symbol: "xmark", solid: false) { library.stop(game.id) }
                VStack(alignment: .leading, spacing: 6) {
                    Text(job.number > 0 ? "Step \(job.number) of 3: \(job.step)" : job.step).font(.callout.weight(.medium))
                    if let p = job.progress { ProgressView(value: p).tint(Theme.accent) }
                    else { ProgressView().progressViewStyle(.linear).tint(Theme.accent) }
                }.frame(maxWidth: 420)
            } else if running {
                Pill(title: "Stop", symbol: "stop.fill", solid: true) { library.stop(game.id) }
                Text("Running").foregroundStyle(Theme.go)
            } else if game.converted {
                Pill(title: "Play", symbol: "play.fill", solid: true) { library.play(game.id) }.disabled(game.missing)
            } else {
                Pill(title: "Convert", symbol: "wand.and.stars", solid: true) { library.convert(game.id) }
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
                .background(.white.opacity(0.14), in: Circle())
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
        ZStack {
            if let game = library.games.first(where: { $0.id == library.opened }) {
                Backdrop(game: game)
                Page(game: game).id(game.id)
            } else {
                Backdrop(game: library.currentGame)
                if library.showAll { Grid() } else { Home() }
            }
        }
        .frame(maxWidth: .infinity, maxHeight: .infinity)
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
        .task { library.listen(); await library.refresh() }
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
            Content().environmentObject(library).frame(minWidth: 920, minHeight: 680)
                .onAppear { delegate.onQuit = { MainActor.assumeIsolated { library.stopAll() } } }
        }
        .windowStyle(.hiddenTitleBar)
        .defaultSize(width: 1180, height: 760)
        .commands {
            CommandGroup(replacing: .newItem) {
                Button("Add Game…") { library.chooseGame() }.keyboardShortcut("o")
            }
        }
    }
}
