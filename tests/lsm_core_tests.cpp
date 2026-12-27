#include "lsm/host_probe.hpp"
#include "lsm/paths.hpp"
#include "lsm/runtime_ready.hpp"
#include "lsm/protocol.hpp"
#include "lsm/compositor.hpp"
#include "lsm/services.hpp"
#include "lsm/app_registry.hpp"
#include "lsm/guest_bridge.hpp"
#include "lsm/shell_integration.hpp"
#include "lsm/vm_manager.hpp"

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <cassert>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>
#include <vector>

#pragma comment(lib, "ws2_32.lib")

#define LSM_CHECK(cond) do { \
    if (!(cond)) { \
        std::cerr << "CHECK FAILED at line " << __LINE__ << ": " #cond "\n"; \
        return 1; \
    } \
} while (0)

int main() {
    std::cout << std::unitbuf;
    std::cout << "[test] 1. Protocol header validation...\n";
    lsm::proto::FrameHeader hdr{};
    hdr.channel = static_cast<uint16_t>(lsm::proto::Channel::Window);
    hdr.type = static_cast<uint16_t>(lsm::proto::MsgType::WindowFrame);
    hdr.payload_size = 1024;
    LSM_CHECK(lsm::proto::validate_header(hdr));
    hdr.payload_size = lsm::proto::LSM_MAX_PAYLOAD_SIZE + 1;
    LSM_CHECK(!lsm::proto::validate_header(hdr));

    std::cout << "[test] 1b. Windows product name normalization...\n";
    LSM_CHECK(lsm::core::normalize_windows_product_name("Windows 10 Home", "26300") ==
              "Windows 11 Home");
    LSM_CHECK(lsm::core::normalize_windows_product_name("Windows 10 Pro", "19045") ==
              "Windows 10 Pro");
    LSM_CHECK(lsm::core::normalize_windows_product_name("Windows 11 Pro", "26100") ==
              "Windows 11 Pro");
    LSM_CHECK(lsm::core::normalize_windows_product_name("Windows 10 Home", "unknown") ==
              "Windows 10 Home");

    // Hardware checks: CI runners have no discrete GPU/Vulkan (and may
    // lack WHPX), so absence is a skip there. On a real LSM host set
    // LSM_REQUIRE_HARDWARE_TESTS=1 to make absence a failure.
    const bool require_hw = std::getenv("LSM_REQUIRE_HARDWARE_TESTS") != nullptr;
    std::cout << "[test] 2. WHPX live partition verification...\n";
    auto whpx = lsm::core::probe_whpx(true);
    if (require_hw || (whpx.dll_present && whpx.hypervisor_present)) {
        LSM_CHECK(whpx.dll_present);
        LSM_CHECK(whpx.hypervisor_present);
        LSM_CHECK(whpx.partition_create_verified);
    } else {
        std::cout << "       SKIP: WHPX/hypervisor not present on this machine\n";
    }

    std::cout << "[test] 3. Vulkan & discrete GPU verification...\n";
    auto gpu = lsm::core::probe_primary_gpu();
    if (require_hw || gpu.vulkan_supported) {
        LSM_CHECK(gpu.vulkan_supported);
        LSM_CHECK(gpu.dedicated_vram_bytes > 0);
    } else {
        std::cout << "       SKIP: no Vulkan GPU on this machine\n";
    }
    std::cout << "       GPU=" << gpu.name
              << " Vulkan=" << gpu.vulkan_api_major << "." << gpu.vulkan_api_minor << "." << gpu.vulkan_api_patch
              << " Win32ExtMem=" << gpu.ext_external_memory_win32 << "\n";

    std::cout << "[test] 4. SharedFolderManager path traversal security...\n";
    lsm::services::SharedFolderManager sfm;
    std::string err;
    LSM_CHECK(!sfm.add_mapping({"bad", "C:\\", "/Volumes/C", false}, err)); // Must block C:\ root
    LSM_CHECK(sfm.add_mapping({"shared", "C:\\LSM\\shared", "/Volumes/LSM-Shared", false}, err));
    std::string resolved;
    LSM_CHECK(sfm.resolve_safe_host_path("shared", "docs/readme.txt", resolved));
    LSM_CHECK(!sfm.resolve_safe_host_path("shared", "../../Windows/System32", resolved)); // Must block traversal

    std::cout << "[test] 5. Mach-O x86_64 & ARM64 & Universal header parser...\n";
    const auto tmp_dir = std::filesystem::temp_directory_path() / "lsm-core-tests";
    std::filesystem::create_directories(tmp_dir);
    const std::string tmp = tmp_dir.string();
    auto write_u32s = [](const std::string& p, const std::vector<uint32_t>& words) {
        std::ofstream f(p, std::ios::binary | std::ios::trunc);
        f.write(reinterpret_cast<const char*>(words.data()), words.size() * sizeof(uint32_t));
    };
    write_u32s(tmp + "\\test_x64.macho", {0xFEEDFACFu, 0x01000007u});
    write_u32s(tmp + "\\test_arm64.macho", {0xFEEDFACFu, 0x0100000Cu});
    LSM_CHECK(lsm::runtime::inspect_macho_architecture(tmp + "\\test_x64.macho") == lsm::runtime::BinaryArch::X86_64);
    LSM_CHECK(lsm::runtime::inspect_macho_architecture(tmp + "\\test_arm64.macho") == lsm::runtime::BinaryArch::Arm64);

    std::cout << "[test] 6. VK -> macOS keycode translation...\n";
    LSM_CHECK(lsm::compositor::vk_to_mac_keycode('A') == 0x00);
    LSM_CHECK(lsm::compositor::vk_to_mac_keycode(VK_RETURN) == 0x24);
    LSM_CHECK(lsm::compositor::vk_to_mac_keycode(VK_LWIN) == 0x37);

    std::cout << "[test] 7. End-to-end GuestBridge -> DirectComposition TCP loopback...\n";
    {
        WSADATA wsa{};
        LSM_CHECK(WSAStartup(MAKEWORD(2, 2), &wsa) == 0);
        SOCKET srv = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        LSM_CHECK(srv != INVALID_SOCKET);
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(17445);
        inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
        int opt = 1;
        setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));
        LSM_CHECK(bind(srv, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0);
        LSM_CHECK(listen(srv, 1) == 0);

        lsm::compositor::RootlessCompositor comp;
        lsm::services::ClipboardBridge clip;
        lsm::services::WasapiAudioBridge audio;
        std::string comp_err;
        LSM_CHECK(comp.start({}, comp_err));

        lsm::runtime::GuestBridge bridge(comp, clip, audio);
        bridge.start("127.0.0.1", 17445);

        std::thread mock_guest([srv]() {
            SOCKET cli = accept(srv, nullptr, nullptr);
            if (cli == INVALID_SOCKET) return;

            const char* title = "Calculator (Loopback Test)";
            lsm::proto::WindowDescriptor desc{};
            desc.window_id = 4242;
            desc.pid = 777;
            desc.bounds = {100, 100, 320, 240};
            desc.visible = 1;
            desc.title_len = static_cast<uint16_t>(std::strlen(title));

            std::vector<uint8_t> wbuf(sizeof(desc) + desc.title_len);
            std::memcpy(wbuf.data(), &desc, sizeof(desc));
            std::memcpy(wbuf.data() + sizeof(desc), title, desc.title_len);

            lsm::proto::FrameHeader hdr{};
            hdr.channel = static_cast<uint16_t>(lsm::proto::Channel::Window);
            hdr.type = static_cast<uint16_t>(lsm::proto::MsgType::WindowCreated);
            hdr.payload_size = static_cast<uint32_t>(wbuf.size());
            send(cli, reinterpret_cast<const char*>(&hdr), sizeof(hdr), 0);
            send(cli, reinterpret_cast<const char*>(wbuf.data()), static_cast<int>(wbuf.size()), 0);

            Sleep(200);

            lsm::proto::WindowFrameHeader fh{};
            fh.window_id = 4242;
            fh.width = 320;
            fh.height = 240;
            fh.stride = 320 * 4;
            fh.pixel_format = 0;

            std::vector<uint8_t> fbuf(sizeof(fh) + fh.stride * fh.height, 0xCC);
            std::memcpy(fbuf.data(), &fh, sizeof(fh));

            hdr.type = static_cast<uint16_t>(lsm::proto::MsgType::WindowFrame);
            hdr.payload_size = static_cast<uint32_t>(fbuf.size());
            send(cli, reinterpret_cast<const char*>(&hdr), sizeof(hdr), 0);
            send(cli, reinterpret_cast<const char*>(fbuf.data()), static_cast<int>(fbuf.size()), 0);

            Sleep(300);
            closesocket(cli);
        });

        for (int i = 0; i < 60 && bridge.frames_received() < 2; ++i) Sleep(25);
        Sleep(150);
        auto wins = comp.list_windows();
        std::cout << "       frames_received=" << bridge.frames_received() << " wins=" << wins.size() << "\n";
        LSM_CHECK(wins.size() == 1);
        LSM_CHECK(wins[0].window_id == 4242);
        LSM_CHECK(wins[0].frames_presented >= 1);
        std::cout << "       Loopback window '" << wins[0].title << "' presented "
                  << wins[0].frames_presented << " hardware frame(s) over TCP!\n";

        bridge.stop();
        mock_guest.join();
        closesocket(srv);
        comp.destroy_window(4242);
        Sleep(50);
        comp.stop();
        WSACleanup();
    }

    std::cout << "[test] 8. Apple .icns -> Windows .ico converter...\n";
    {
        // Construct a minimal valid .icns containing an ic08 PNG chunk
        std::vector<uint8_t> icns = {
            'i','c','n','s', 0,0,0,32,
            'i','c','0','8', 0,0,0,24,
            0x89,'P','N','G',0x0D,0x0A,0x1A,0x0A,
            0,0,0,0, 0,0,0,0
        };
        std::ofstream f(tmp + "\\test.icns", std::ios::binary | std::ios::trunc);
        f.write(reinterpret_cast<const char*>(icns.data()), icns.size());
        f.close();
        LSM_CHECK(lsm::runtime::convert_icns_to_ico(tmp + "\\test.icns", tmp + "\\test.ico"));
        LSM_CHECK(std::filesystem::file_size(tmp + "\\test.ico") == 22 + 16);
    }

    std::cout << "[test] 9. WSM install root / Manager UI discovery...\n";
    {
        namespace fs = std::filesystem;
        // Source/build tree: exe four levels below the tree root
        // (build\windows\bin\Release). The ancestor search used to
        // stop one level short, fell back to %LOCALAPPDATA%\LSM with
        // no UI, and the Manager window stayed black.
        const fs::path tree = tmp_dir / "wsm-tree";
        fs::remove_all(tree);
        fs::create_directories(tree / "src" / "lsm-manager");
        { std::ofstream(tree / "src" / "lsm-manager" / "index.html") << "<html></html>"; }
        const fs::path exe_dir = tree / "build" / "windows" / "bin" / "Release";
        fs::create_directories(exe_dir);
        LSM_CHECK(lsm::core::find_install_root_from(exe_dir) == tree.string());
        LSM_CHECK(lsm::core::manager_ui_dir_under(tree) ==
                  (tree / "src" / "lsm-manager").string());
        // Installed tree: <root>\ui beside <root>\bin.
        const fs::path installed = tmp_dir / "wsm-installed";
        fs::remove_all(installed);
        fs::create_directories(installed / "ui");
        { std::ofstream(installed / "ui" / "index.html") << "<html></html>"; }
        fs::create_directories(installed / "bin");
        LSM_CHECK(lsm::core::find_install_root_from(installed / "bin") ==
                  installed.string());
        LSM_CHECK(lsm::core::manager_ui_dir_under(installed) ==
                  (installed / "ui").string());
        // A same-named folder without the entry page is not a root.
        const fs::path decoy = tmp_dir / "wsm-decoy";
        fs::remove_all(decoy);
        fs::create_directories(decoy / "ui");
        fs::create_directories(decoy / "bin");
        LSM_CHECK(lsm::core::manager_ui_dir_under(decoy).empty());
        LSM_CHECK(lsm::core::find_install_root_from(decoy / "bin").empty() ||
                  lsm::core::find_install_root_from(decoy / "bin") != decoy.string());
    }

    std::cout << "[test] 10. WSM VM config environment overrides...\n";
    {
        // WSM_* names win; LSM_* remain compatibility aliases. The
        // Windows GPU is reims-vgpu always (no stock-VGA fallback).
        SetEnvironmentVariableA("WSM_ROOT", "C:\\WSM-root");
        SetEnvironmentVariableA("WSM_VM_NAME", "Tahoe");
        SetEnvironmentVariableA("WSM_QEMU_BINARY", "C:\\custom\\qemu-system-x86_64.exe");
        lsm::core::VmConfig cfg;
        LSM_CHECK(cfg.name == "Tahoe");
        LSM_CHECK(cfg.qemu_binary == "C:\\custom\\qemu-system-x86_64.exe");
        LSM_CHECK(cfg.system_disk ==
                  "C:\\WSM-root\\runtime\\reims-ctl\\vms\\Tahoe\\disk.qcow2");
        LSM_CHECK(cfg.enable_reims_vgpu);
        lsm::core::VmManager vm;
        const std::string cmd = vm.build_qemu_command(cfg);
        LSM_CHECK(cmd.find("-accel whpx") != std::string::npos);
        LSM_CHECK(cmd.find("-device reims-graphics-pci") != std::string::npos);
        LSM_CHECK(cmd.find("Windows Subsystem for macOS") != std::string::npos);
        SetEnvironmentVariableA("WSM_ROOT", nullptr);
        SetEnvironmentVariableA("WSM_VM_NAME", "..\\evil");
        SetEnvironmentVariableA("WSM_QEMU_BINARY", nullptr);
        lsm::core::VmConfig fallback;
        LSM_CHECK(fallback.name == "lsm-default");  // compatibility default
        SetEnvironmentVariableA("WSM_VM_NAME", nullptr);
    }

    std::cout << "[test] 11. Runtime readiness for non-default VMs...\n";
    {
        namespace fs = std::filesystem;
        auto make_vm = [](const fs::path& root, const std::string& name,
                          bool installing) {
            const fs::path dir = root / "runtime" / "reims-ctl" / "vms" / name;
            fs::create_directories(dir);
            std::ofstream(dir / "vm.toml") << "name = \"" << name << "\"\n";
            std::ofstream(dir / "disk.qcow2") << "qcow2";
            if (installing) std::ofstream(dir / "lsm-installing") << "x\n";
        };
        auto read_file = [](const fs::path& path) {
            std::ifstream f(path);
            return std::string(std::istreambuf_iterator<char>(f),
                               std::istreambuf_iterator<char>());
        };
        // Empty root: not ready, nothing to adopt.
        const fs::path empty = tmp_dir / "ready-empty";
        fs::remove_all(empty);
        fs::create_directories(empty);
        LSM_CHECK(!lsm::core::runtime_ready(empty.string()));
        LSM_CHECK(lsm::core::adopt_existing_runtime(empty.string()).empty());
        // A complete VM under a non-default name is ready even without
        // the marker, and adopting it backfills marker + selected-vm
        // without arming the post-setup cleanup.
        const fs::path tahoe = tmp_dir / "ready-tahoe";
        fs::remove_all(tahoe);
        make_vm(tahoe, "Tahoe", false);
        make_vm(tahoe, "Tahoe-arch-oc-backup", false);
        fs::remove(tahoe / "runtime" / "reims-ctl" / "vms" /
                   "Tahoe-arch-oc-backup" / "vm.toml");
        LSM_CHECK(lsm::core::existing_runtime_vms(tahoe.string()) ==
                  std::vector<std::string>{"Tahoe"});
        LSM_CHECK(lsm::core::runtime_ready(tahoe.string()));
        LSM_CHECK(lsm::core::adopt_existing_runtime(tahoe.string()) == "Tahoe");
        LSM_CHECK(read_file(tahoe / "runtime" / "config" /
                            "runtime-ready.json")
                      .find("\"vm\":\"Tahoe\"") != std::string::npos);
        LSM_CHECK(read_file(tahoe / "runtime" / "config" / "selected-vm") ==
                  "Tahoe\n");
        // The adopted VM's own cleanup-skip marker (parity
        // item 60), not the old shared setup-cleaned that would
        // also skip a later-provisioned VM's cleanup.
        LSM_CHECK(fs::exists(tahoe / "runtime" / "config" /
                             "setup-cleaned-Tahoe"));
        LSM_CHECK(!fs::exists(tahoe / "runtime" / "config" /
                              "setup-cleaned"));
        // Adopting again is a no-op once the marker exists.
        LSM_CHECK(lsm::core::adopt_existing_runtime(tahoe.string()).empty());
        // A VM still installing does not count as ready.
        const fs::path busy = tmp_dir / "ready-installing";
        fs::remove_all(busy);
        make_vm(busy, "Tahoe", true);
        LSM_CHECK(!lsm::core::runtime_ready(busy.string()));
        LSM_CHECK(lsm::core::adopt_existing_runtime(busy.string()).empty());
        // Provisioning finish records readiness for any VM name and
        // selects it when no default/selection exists.
        const fs::path fresh = tmp_dir / "ready-fresh";
        fs::remove_all(fresh);
        make_vm(fresh, "Sequoia", false);
        LSM_CHECK(lsm::core::mark_runtime_ready(fresh.string(), "Sequoia"));
        LSM_CHECK(read_file(fresh / "runtime" / "config" /
                            "runtime-ready.json")
                      .find("\"vm\":\"Sequoia\"") != std::string::npos);
        LSM_CHECK(read_file(fresh / "runtime" / "config" / "selected-vm") ==
                  "Sequoia\n");
        // An existing valid selection is never overridden, and with
        // several non-default VMs adoption does not guess a selection.
        const fs::path multi = tmp_dir / "ready-multi";
        fs::remove_all(multi);
        make_vm(multi, "Alpha", false);
        make_vm(multi, "Beta", false);
        LSM_CHECK(lsm::core::runtime_ready(multi.string()));
        LSM_CHECK(!lsm::core::adopt_existing_runtime(multi.string()).empty());
        LSM_CHECK(!fs::exists(multi / "runtime" / "config" / "selected-vm"));
    }

    std::cout << "[test] ALL 11 CORE & INTEGRATION TESTS PASSED!\n";
    return 0;
}
