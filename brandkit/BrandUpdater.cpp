#include "BrandUpdater.h"

#include <juce_cryptography/juce_cryptography.h>

#if JUCE_WINDOWS
 #define NOMINMAX
 #include <windows.h>
 #include <shobjidl.h>
 #include <shellapi.h>
#elif JUCE_MAC
 #include <sys/xattr.h>
#endif

#ifndef BRANDKIT_OWNER
 #define BRANDKIT_OWNER "Yeldor"
#endif

namespace brandkit
{
using namespace juce;

namespace
{
    const String repoUrl { "https://github.com/" BRANDKIT_OWNER "/" BRANDKIT_REPO };
    constexpr int timeoutMs = 10000;

    // The tag keeps this literal findable in the binary, so the release test can
    // make a copy of the shipped file believe it is an older version.
    constexpr const char versionTag[] = "BRANDKIT_VERSION=" BRANDKIT_VERSION;
    const char* volatile versionTagPtr = versionTag;
    String currentVersion() { return String (versionTagPtr).fromFirstOccurrenceOf ("=", false, false); }

    // Outlives the editor windows: once a new file is in place, this copy of the
    // plugin is the old one until the DAW restarts.
    std::atomic<bool> restartPending { false };

    String sha256 (const File& f)
    {
        FileInputStream in (f);
        return in.openedOk() ? SHA256 (in).toHexString().toLowerCase() : String();
    }

    std::unique_ptr<InputStream> open (const String& address, int& status)
    {
        return URL (address).createInputStream (URL::InputStreamOptions (URL::ParameterHandling::inAddress)
                                                    .withConnectionTimeoutMs (timeoutMs)
                                                    .withExtraHeaders ("User-Agent: " BRANDKIT_REPO "-Updater\r\n")
                                                    .withStatusCode (&status));
    }

   #if JUCE_MAC
    /** X.vst3/Contents/MacOS/X  ->  X.vst3 */
    File bundleOf (const File& binary) { return binary.getParentDirectory().getParentDirectory().getParentDirectory(); }
   #endif
}

//==============================================================================
Updater::Updater() : Thread (BRANDKIT_NAME " updater")
{
    if (restartPending) { state = State::needsRestart; message = "Updated. Restart your DAW to finish."; }
}

std::shared_ptr<Updater> Updater::shared()
{
    // Weak on purpose: if the DAW quits with a window still open, nothing here may
    // wait for a thread that Windows has already killed.
    static std::weak_ptr<Updater> current;
    auto u = current.lock();
    if (u == nullptr) current = u = std::make_shared<Updater>();
    return u;
}

Updater::~Updater()
{
    // Every wait inside run() has a timeout, so this returns soon after the
    // editor closes, and a half-done download is simply thrown away.
    stopThread (-1);
}

void Updater::update (void* ownerWindow)
{
    if (isThreadRunning() || restartPending) return;

   #if JUCE_WINDOWS || JUCE_MAC
    if (! JUCEApplicationBase::isStandaloneApp())
    {
        owner = ownerWindow;
        set (State::checking, "Checking...");
        startThread();
        return;
    }
   #endif
    ignoreUnused (ownerWindow);
    releasesPage().launchInDefaultBrowser();
}

Updater::State Updater::getState() const  { const ScopedLock sl (lock); return state; }
String Updater::getMessage() const        { const ScopedLock sl (lock); return message; }
bool Updater::isBusy() const              { const auto s = getState(); return s == State::checking || s == State::downloading || s == State::installing; }
URL Updater::releasesPage()               { return URL (repoUrl + "/releases/latest"); }

void Updater::set (State s, const String& m)
{
    { const ScopedLock sl (lock); state = s; message = m; }
    sendChangeMessage();
}

bool Updater::isNewer (const String& candidate, const String& current)
{
    const auto a = StringArray::fromTokens (candidate, ".", {}), b = StringArray::fromTokens (current, ".", {});
    for (int i = 0; i < jmax (a.size(), b.size()); ++i)
        if (const int d = a[i].getIntValue() - b[i].getIntValue(); d != 0)
            return d > 0;
    return false;
}

void Updater::run()
{
    auto fail = [this] (const String& why) { if (! threadShouldExit()) set (State::failed, why); };

    // 1. What is the newest version?
    int status = 0;
    var manifest;
    if (auto in = open (repoUrl + "/releases/latest/download/latest.json", status); in != nullptr && status == 200)
        manifest = JSON::parse (in->readEntireStreamAsString());
    if (threadShouldExit()) return;
    if (! manifest.isObject())
        return fail (status == 0 ? "Can't reach GitHub. Check your connection." : "No update info on GitHub (" + String (status) + ").");

    const auto version = manifest["version"].toString();
    const auto entry = manifest["files"][BRANDKIT_KEY];
    const auto fileName = entry["file"].toString(), wantedHash = entry["sha256"].toString().toLowerCase();
    if (! isNewer (version, currentVersion())) return set (State::upToDate, "You have the latest version.");
    if (! version.containsOnly ("0123456789.") || fileName != File::createLegalFileName (fileName) || fileName.isEmpty() || wantedHash.length() != 64)
        return fail ("The update info on GitHub looks wrong.");

    const auto installed = File::getSpecialLocation (File::currentExecutableFile);
   #if JUCE_MAC
    // The Mac download holds the VST3 and the Audio Unit. This one is whichever the DAW loaded.
    const auto wantedBundle = "*" + bundleOf (installed).getFileExtension();
    if (! bundleOf (installed).getParentDirectory().hasWriteAccess())
    {
        MessageManager::callAsync ([] { releasesPage().launchInDefaultBrowser(); });
        return fail ("This folder is locked. Get " + version + " from GitHub.");
    }
   #else
    const String wantedBundle { "*.vst3" };
   #endif

    // 2. Download it to a fresh temp folder, which is removed again at the end.
    struct TempFolder
    {
        File dir { File::getSpecialLocation (File::tempDirectory).getChildFile ("PluginUpdate-" + Uuid().toString()) };
        TempFolder()  { dir.createDirectory(); }
        ~TempFolder() { dir.deleteRecursively(); }
    } temp;

    const auto zip = temp.dir.getChildFile ("update.zip");
    {
        set (State::downloading, "Downloading " + version + "...");
        auto in = open (repoUrl + "/releases/download/v" + version + "/" + URL::addEscapeChars (fileName, false), status);
        if (in == nullptr || status != 200) return fail ("Download failed. Click to try again.");
        const auto total = in->getTotalLength();
        FileOutputStream out (zip);
        HeapBlock<char> buf (65536);
        int64 done = 0; int shown = -1;
        for (;;)
        {
            if (threadShouldExit()) return;
            const int n = in->read (buf, 65536);
            if (n <= 0) break;
            if (! out.write (buf, (size_t) n)) return fail ("Not enough disk space for the update.");
            done += n;
            if (const int pct = total > 0 ? (int) (done * 100 / total) : -1; pct != shown)
                set (State::downloading, "Downloading " + version + "  " + String (shown = pct) + "%");
        }
        out.flush();
    }
    if (sha256 (zip) != wantedHash) return fail ("Download was damaged. Click to try again.");

    // 3. Unpack and swap.
    set (State::installing, "Installing " + version + "...");
    const auto unpacked = temp.dir.getChildFile ("new");
    if (ZipFile (zip).uncompressTo (unpacked).failed()) return fail ("Couldn't unpack the update.");
    const auto bundles = unpacked.findChildFiles (File::findDirectories, false, wantedBundle);
    if (bundles.size() != 1 || threadShouldExit()) return fail ("Couldn't unpack the update.");

    if (const auto r = swapPlugin (bundles[0], installed, currentVersion(), owner); r.failed())
        return fail (r.getErrorMessage());

    restartPending = true;
    set (State::needsRestart, "Updated to " + version + ". Restart your DAW to finish.");
}

//==============================================================================
#if JUCE_WINDOWS
namespace
{
    bool canWriteTo (const File& dir)
    {
        const auto probe = dir.getChildFile ("update-" + Uuid().toString() + ".tmp");
        const bool ok = probe.create().wasOk();
        probe.deleteFile();
        return ok;
    }

    struct Copy { File from, toDir; String name; };
    template <typename Fn> struct OnExit { Fn fn; ~OnExit() { fn(); } };
    template <typename Fn> OnExit (Fn) -> OnExit<Fn>;

    /** For a folder that needs administrator rights: Explorer's own file
        operation, so Windows shows its normal permission prompt, once. */
    HRESULT shellSwap (const File& installed, const String& parkedName, const Array<File>& junk, const std::vector<Copy>& copies, HWND owner)
    {
        const auto com = CoInitializeEx (nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        const OnExit uninit { [com] { if (SUCCEEDED (com)) CoUninitialize(); } };

        IFileOperation* op = nullptr;
        auto hr = CoCreateInstance (__uuidof (FileOperation), nullptr, CLSCTX_ALL, IID_PPV_ARGS (&op));
        if (FAILED (hr)) return hr;
        const OnExit release { [op] { op->Release(); } };

        op->SetOperationFlags (FOF_SILENT | FOF_NOCONFIRMATION | FOF_NOERRORUI | FOF_NOCONFIRMMKDIR | FOFX_SHOWELEVATIONPROMPT | FOFX_REQUIREELEVATION);
        if (owner != nullptr) op->SetOwnerWindow (owner);

        auto item = [] (const File& f)
        {
            IShellItem* i = nullptr;
            SHCreateItemFromParsingName (f.getFullPathName().toWideCharPointer(), nullptr, IID_PPV_ARGS (&i));
            return i;
        };
        std::vector<IShellItem*> items;
        const OnExit releaseItems { [&items] { for (auto* i : items) i->Release(); } };
        auto keep = [&items] (IShellItem* i) { if (i != nullptr) items.push_back (i); return i; };

        for (auto& f : junk)
            if (auto* i = keep (item (f))) op->DeleteItem (i, nullptr);
        auto* old = keep (item (installed));
        if (old == nullptr) return E_FAIL;
        op->RenameItem (old, parkedName.toWideCharPointer(), nullptr);
        for (auto& c : copies)
        {
            auto* from = keep (item (c.from)); auto* to = keep (item (c.toDir));
            if (from == nullptr || to == nullptr) return E_FAIL;
            op->CopyItem (from, to, c.name.toWideCharPointer(), nullptr);
        }
        hr = op->PerformOperations();
        BOOL aborted = FALSE;
        op->GetAnyOperationsAborted (&aborted);
        return FAILED (hr) ? hr : (aborted ? HRESULT_FROM_WIN32 (ERROR_CANCELLED) : S_OK);
    }
}

Result swapPlugin (const File& newBundle, const File& installed, const String& oldVersion, void* ownerWindow, bool forceShellCopy)
{
    const auto newBinary = newBundle.getChildFile ("Contents/x86_64-win").getChildFile (newBundle.getFileName());
    const auto newInfo   = newBundle.getChildFile ("Contents/Resources/moduleinfo.json");
    const auto dir       = installed.getParentDirectory();
    if (! newBinary.existsAsFile() || ! installed.existsAsFile()) return Result::fail ("The update is missing its plugin file.");

    // Windows won't overwrite a DLL that is in use, but it will rename it. The
    // running copy is parked next to the new one and cleaned up next time.
    const auto parked = dir.getChildFile (installed.getFileNameWithoutExtension() + ".previous-" + oldVersion);
    const auto junk = dir.findChildFiles (File::findFiles, false, installed.getFileNameWithoutExtension() + ".previous-*");
    const auto infoDir = dir.getParentDirectory().getChildFile ("Resources");
    const bool copyInfo = newInfo.existsAsFile() && dir.getFileName() == "x86_64-win" && infoDir.isDirectory();
    const auto wanted = sha256 (newBinary);
    auto finished = [&] { return sha256 (installed) == wanted; };

    if (canWriteTo (dir) && ! forceShellCopy)
    {
        const auto incoming = dir.getChildFile (installed.getFileNameWithoutExtension() + ".incoming");
        for (auto& f : junk) f.deleteFile();
        incoming.deleteFile();
        if (! newBinary.copyFileTo (incoming) || sha256 (incoming) != wanted) { incoming.deleteFile(); return Result::fail ("Couldn't write the update. Is the disk full?"); }

        if (! MoveFileExW (installed.getFullPathName().toWideCharPointer(), parked.getFullPathName().toWideCharPointer(), MOVEFILE_REPLACE_EXISTING))
        {
            incoming.deleteFile();
            return Result::fail ("The plugin file is locked. Restart your DAW and try again.");
        }
        if (! MoveFileExW (incoming.getFullPathName().toWideCharPointer(), installed.getFullPathName().toWideCharPointer(), 0))
        {
            MoveFileExW (parked.getFullPathName().toWideCharPointer(), installed.getFullPathName().toWideCharPointer(), 0);
            incoming.deleteFile();
            return Result::fail ("Couldn't install the update. Nothing was changed.");
        }
        if (copyInfo) newInfo.copyFileTo (infoDir.getChildFile ("moduleinfo.json"));
        return finished() ? Result::ok() : Result::fail ("Couldn't install the update. Reinstall from GitHub.");
    }

    std::vector<Copy> copies { { newBinary, dir, installed.getFileName() } };
    if (copyInfo) copies.push_back ({ newInfo, infoDir, "moduleinfo.json" });

    const auto hr = shellSwap (installed, parked.getFileName(), junk, copies, (HWND) ownerWindow);
    if (finished()) return Result::ok();

    if (parked.existsAsFile() && ! installed.existsAsFile())    // renamed but not replaced: put it back
        shellSwap (parked, installed.getFileName(), {}, {}, (HWND) ownerWindow);

    return Result::fail (hr == HRESULT_FROM_WIN32 (ERROR_CANCELLED) || (hr & 0xffff) == ERROR_CANCELLED
                             ? "Needs Windows permission to install. Click to retry."
                             : "Couldn't install the update. Close other DAWs and retry.");
}
#elif JUCE_MAC
namespace
{
    /** Puts newBundle where oldBundle is. The running copy keeps working after its
        files are gone, so the old bundle can go as soon as the new one is in place. */
    Result replaceBundle (const File& newBundle, const File& oldBundle)
    {
        auto binaryIn = [] (const File& bundle) { return bundle.getChildFile ("Contents/MacOS").findChildFiles (File::findFiles, false)[0]; };
        const auto wanted = sha256 (binaryIn (newBundle));
        if (wanted.isEmpty() || ! oldBundle.isDirectory()) return Result::fail ("The update is missing its plugin file.");

        // Hidden names without a plugin extension, so a DAW never scans a half-finished copy.
        const auto dir = oldBundle.getParentDirectory();
        const auto incoming = dir.getChildFile ("." + oldBundle.getFileName() + "-incoming"), parked = dir.getChildFile ("." + oldBundle.getFileName() + "-previous");
        incoming.deleteRecursively();
        parked.deleteRecursively();
        if (! newBundle.copyDirectoryTo (incoming) || sha256 (binaryIn (incoming)) != wanted)
        {
            incoming.deleteRecursively();
            return Result::fail ("Couldn't write the update. Is the disk full?");
        }
        binaryIn (incoming).setExecutePermission (true);

        // Some DAWs mark every file they write as "from the internet", and macOS would then refuse to
        // load the plugin. The download has already been checked against its SHA-256.
        auto clearMark = [] (const File& f) { removexattr (f.getFullPathName().toRawUTF8(), "com.apple.quarantine", XATTR_NOFOLLOW); };
        clearMark (incoming);
        for (auto& f : incoming.findChildFiles (File::findFilesAndDirectories, true)) clearMark (f);

        auto move = [] (const File& from, const File& to) { return ::rename (from.getFullPathName().toRawUTF8(), to.getFullPathName().toRawUTF8()) == 0; };
        if (! move (oldBundle, parked))
        {
            incoming.deleteRecursively();
            return Result::fail ("The plugin file is locked. Restart your DAW and try again.");
        }
        if (! move (incoming, oldBundle))
        {
            move (parked, oldBundle);
            incoming.deleteRecursively();
            return Result::fail ("Couldn't install the update. Nothing was changed.");
        }
        parked.deleteRecursively();
        return Result::ok();
    }
}

Result swapPlugin (const File& newBundle, const File& installed, const String&, void*, bool)
{
    const auto bundle = bundleOf (installed);
    if (const auto r = replaceBundle (newBundle, bundle); r.failed()) return r;

    // Keep the VST3 and the Audio Unit on the same version when both are installed side by side.
    const bool isVst3 = bundle.hasFileExtension ("vst3");
    const auto twin = bundle.getParentDirectory().getSiblingFile (isVst3 ? "Components" : "VST3")
                            .getChildFile (bundle.getFileName()).withFileExtension (isVst3 ? "component" : "vst3");
    const auto newTwin = newBundle.withFileExtension (twin.getFileExtension());
    if (twin.isDirectory() && newTwin.isDirectory()) replaceBundle (newTwin, twin);
    return Result::ok();
}
#else
Result swapPlugin (const File&, const File&, const String&, void*, bool) { return Result::fail ("Get the new version from GitHub."); }
#endif
}
