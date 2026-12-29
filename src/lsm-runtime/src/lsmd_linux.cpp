// LSM Linux daemon: Manager HTTP API + VM/QMP/guest-bridge/WebDAV ownership.
#include "lsm/app_registry.hpp"
#include "lsm/app_icon_convert.hpp"
#include "lsm/app_install_status.hpp"
#include "lsm/app_launch_status.hpp"
#include "lsm/daemon_diagnostic_answers.hpp"
#include "lsm/vm_power_answers.hpp"
#include "lsm/window_list_answers.hpp"
#include "lsm/guest_connected_answers.hpp"
#include "lsm/stream_status_answers.hpp"
#include "lsm/vm_list_answers.hpp"
#include "lsm/vm_folder_listing.hpp"
#include "lsm/vm_settings_answers.hpp"
#include "lsm/vm_export_delete_answers.hpp"
#include "lsm/vm_sip_answers.hpp"
#include "lsm/disk_answers.hpp"
#include "lsm/vm_select_answers.hpp"
#include "lsm/apps_shortcut_remove_answers.hpp"
#include "lsm/setup_storage_answers.hpp"
#include "lsm/path_answers.hpp"
#include "lsm/vm_install_answers.hpp"
#include "lsm/vm_status_answers.hpp"
#include "lsm/compositor.hpp"
#include "lsm/guest_bridge.hpp"
#include "lsm/graphical_session_linux.hpp"
#include "lsm/host_probe.hpp"
#include "lsm/install_progress.hpp"
#include "lsm/import_job_state.hpp"
#include "lsm/setup_progress_answers.hpp"
#include "lsm/provision_status_answers.hpp"
#include "lsm/desktop_open_answers.hpp"
#include "lsm/internal_save_answers.hpp"
#include "lsm/secret_file.hpp"
#include "lsm/daemon_route_methods.hpp"
#include "lsm/daemon_unknown_route_answers.hpp"
#include "lsm/daemon_toggle_answers.hpp"
#include "lsm/ui_scale_answers.hpp"
#include "lsm/daemon_error_answers.hpp"
#include "lsm/daemon_misc_answers.hpp"
#include "lsm/share_answers.hpp"
#include "lsm/linux_settings_answers.hpp"
#include "lsm/compositor_test_answers.hpp"
#include "lsm/smbios_apply_answers.hpp"
#include "lsm/daemon_json_string.hpp"
#include "lsm/daemon_json_value.hpp"
#include "lsm/daemon_kv.hpp"
#include "lsm/display_mode_answers.hpp"
#include "lsm/dock_visibility.hpp"
#include "lsm/display_backend.hpp"
#include "lsm/display_scale_answers.hpp"
#include "lsm/daemon_query.hpp"
#include "lsm/daemon_http_request.hpp"
#include "lsm/daemon_http_response.hpp"
#include "lsm/daemon_http_send.hpp"
#include "lsm/fs_open_answers.hpp"
#include "lsm/daemon_args.hpp"
#include "lsm/daemon_ui_file.hpp"
#include "lsm/setup_plan_answers.hpp"
#include "lsm/runtime_command_answers.hpp"
#include "lsm/vm_install_catalog_answers.hpp"
#include "lsm/paths.hpp"
#include "lsm/provisioner.hpp"
#include "lsm/fresh_install.hpp"
#include "lsm/qmp_unix.hpp"
#include "lsm/services.hpp"
#include "lsm/shell_integration.hpp"
#include "lsm/disk_import.hpp"
#include "lsm/vm_import.hpp"
#include "lsm/vm_import_export_contract.hpp"
#include "lsm/vm_install.hpp"
#include "lsm/goldengate_install.hpp"
#include "lsm/guest_session_policy.hpp"
#include "lsm/guest_app_sync.hpp"
#include "lsm/setup_options.hpp"
#include "lsm/import_agent_iso_cli.hpp"
#include "lsm/shared_folders_linux.hpp"
#include "lsm/smbios.hpp"
#include "lsm/updater.hpp"
#include "lsm/update_install_answers.hpp"
#include "lsm/vm_compact_answers.hpp"
#include "lsm/usb_daemon_answers.hpp"
#include "lsm/usb_devices_answers.hpp"
#include "lsm/usb_devices_linux.hpp"
#include "lsm/version.hpp"
#include "lsm/intel_igpu_preset.hpp"
#include "lsm/vm_manager.hpp"
#include "lsm/webdav_server.hpp"
#include <algorithm>
#include <arpa/inet.h>
#include <atomic>
#include <cctype>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <mutex>
#include <netinet/in.h>
#include <random>
#include <set>
#include <sstream>
#include <sched.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <utility>
#include <vector>
namespace fs=std::filesystem;
namespace {
std::atomic<bool> g_stop{false};
// First SIGINT/SIGTERM asks the accept and idle loops to stop; a
// second one exits immediately, so a daemon stuck in a blocking call
// (measured 2026-12-07: idle thread parked in poll, main thread in
// join, SIGTERM never took effect) can always be terminated.
void on_signal(int){if(g_stop.exchange(true))std::_Exit(0);}
std::string esc(const std::string& s){std::string o;for(char c:s){if(c=='"'||c=='\\')o+='\\';if(c=='\n')o+="\\n";else if(c=='\r')o+="\\r";else o+=c;}return o;}
std::string ok_json(bool ok,const std::string& extra=""){return std::string("{\"ok\":")+(ok?"true":"false")+extra+"}";}
std::string err_json(const std::string& e){return lsm::runtime::daemon_error_json(e);}
// User-facing text carries the LSM name only: upstream runtime
// output quoted into an error is rebranded on the way out (the raw
// output stays in the logs for diagnosis).
std::string rebrand_display(std::string s){
 const std::pair<const char*,const char*> kMap[]={
  {"Reims vGPU","Linux Subsystem for macOS"},{"reims-vgpu","LSM"},
  {"ReimsGraphics","LSMGraphics"},{"reims-ctl","LSM runtime"},
  {"reims-util","LSM runtime"},{"reims","LSM"},{"Reims","LSM"}};
 for(auto&[from,to]:kMap){
   std::string::size_type p=0;
   while((p=s.find(from,p))!=std::string::npos){s.replace(p,std::string(from).size(),to);p+=std::string(to).size();}
 }
 return s;
}
std::string failure_detail(const std::string& out,int rc,const std::string& what){
 std::string detail=rebrand_display(out);
 while(!detail.empty()&&(detail.back()=='\n'||detail.back()=='\r'||detail.back()==' '))detail.pop_back();
 if(!detail.empty())return detail;
 return what+" exited with code "+std::to_string(rc)+" and produced no output. "+
        "Check that the LSM/QEMU runtime assets are installed in the current LSM root, then try again.";
}
std::string read_file(const fs::path& p){std::ifstream f(p,std::ios::binary);return std::string(std::istreambuf_iterator<char>(f),std::istreambuf_iterator<char>());}
// Shared with Windows (parity item 107);
// the decoding and bytes are unchanged.
std::string query_get(const std::string& q,const std::string& key){
 return lsm::runtime::daemon_query_get(q,key);
}
// Shared with Windows (parity item 106);
// the escape decoding and bytes are
// unchanged.
std::string json_string(const std::string& body,const std::string& key){
 return lsm::runtime::daemon_json_string(body,key);
}
// Shared with Windows (parity item 108);
// the scan window, fallback and bytes
// are unchanged.
bool json_bool(const std::string& body,const std::string& key,bool fallback){
 return lsm::runtime::daemon_json_bool(body,key,fallback);
}
long long json_ll(const std::string& body,const std::string& key,long long fallback){
 return lsm::runtime::daemon_json_ll(body,key,fallback);
}
// Shared with Windows (parity item 222);
// the partial-send loop and bytes are
// unchanged.
bool send_all(int s,const std::string& d){
 return lsm::runtime::daemon_http_send_all(d,[s](const char* p,size_t n)->long long{
  return static_cast<long long>(::send(s,p,n,MSG_NOSIGNAL));});
}
// Shared with Windows (parity item 111);
// the head and bytes are unchanged.
std::string http_resp(int code,const std::string& body,const std::string& type="application/json; charset=utf-8"){
 return lsm::runtime::daemon_http_response(code,body,lsm::core::resolve_manager_port(),type);
}
bool has_cmd(const char* n){const char*p=std::getenv("PATH");if(!p)return false;std::string s=p;size_t b=0;while(b<=s.size()){auto e=s.find(':',b);std::string d=s.substr(b,e==std::string::npos?std::string::npos:e-b);if(d.empty())d=".";if(::access((d+"/"+n).c_str(),X_OK)==0)return true;if(e==std::string::npos)break;b=e+1;}return false;}
int run_argv(const std::vector<std::string>& argv,std::string* out=nullptr){
 int pipefd[2]={-1,-1};if(out&&::pipe(pipefd)!=0)return 127;
 pid_t pid=::fork();if(pid<0)return 127;
 if(pid==0){if(out){::dup2(pipefd[1],STDOUT_FILENO);::dup2(pipefd[1],STDERR_FILENO);::close(pipefd[0]);::close(pipefd[1]);}
  std::vector<char*> a;for(auto&s:argv)a.push_back(const_cast<char*>(s.c_str()));a.push_back(nullptr);::execvp(a[0],a.data());::_exit(127);}
 if(out){::close(pipefd[1]);char buf[4096];ssize_t n;out->clear();while((n=::read(pipefd[0],buf,sizeof(buf)))>0)out->append(buf,static_cast<size_t>(n));::close(pipefd[0]);}
 int st=0;::waitpid(pid,&st,0);return WIFEXITED(st)?WEXITSTATUS(st):1;
}
// Like run_argv, but invokes on_line for each output line as it
// arrives (installer progress markers) while still capturing all
// output for the failure tail.
int run_argv_stream(const std::vector<std::string>& argv,std::string* out,
                    const std::function<void(const std::string&)>& on_line){
 int pipefd[2]={-1,-1};if(::pipe(pipefd)!=0)return 127;
 pid_t pid=::fork();if(pid<0)return 127;
 if(pid==0){::dup2(pipefd[1],STDOUT_FILENO);::dup2(pipefd[1],STDERR_FILENO);
  ::close(pipefd[0]);::close(pipefd[1]);
  std::vector<char*> a;for(auto&s:argv)a.push_back(const_cast<char*>(s.c_str()));a.push_back(nullptr);
  ::execvp(a[0],a.data());::_exit(127);}
 ::close(pipefd[1]);char buf[4096];ssize_t n;std::string pending;
 if(out)out->clear();
 while((n=::read(pipefd[0],buf,sizeof(buf)))>0){
  if(out)out->append(buf,static_cast<size_t>(n));
  pending.append(buf,static_cast<size_t>(n));
  size_t pos;while((pos=pending.find('\n'))!=std::string::npos){
   std::string line=pending.substr(0,pos);pending.erase(0,pos+1);
   if(!line.empty()&&line.back()=='\r')line.pop_back();
   on_line(line);}}
 if(!pending.empty())on_line(pending);
 ::close(pipefd[0]);int st=0;::waitpid(pid,&st,0);
 return WIFEXITED(st)?WEXITSTATUS(st):1;
}
void spawn_detached(const std::vector<std::string>& argv){
 pid_t pid=::fork();if(pid!=0)return;::setsid();pid_t p2=::fork();if(p2!=0)_exit(0);
 std::vector<char*> a;for(auto&s:argv)a.push_back(const_cast<char*>(s.c_str()));a.push_back(nullptr);::execvp(a[0],a.data());::_exit(127);
}
fs::path exe_dir(){char buf[4096]{};ssize_t n=::readlink("/proc/self/exe",buf,sizeof(buf)-1);if(n<=0)return fs::current_path();return fs::path(std::string(buf,static_cast<size_t>(n))).parent_path();}
std::string find_ui_dir(const std::string& root){
 std::vector<fs::path> c;
 if(const char*e=(std::getenv("LSM_MANAGER_DIR")?std::getenv("LSM_MANAGER_DIR"):std::getenv("WSM_MANAGER_DIR"));e&&*e)c.emplace_back(e);
 c.push_back(fs::path(root)/"ui");c.push_back(fs::path(root)/"share"/"lsm"/"manager");
 c.push_back(exe_dir()/".."/"share"/"lsm"/"manager");c.push_back(exe_dir()/".."/".."/"src"/"lsm-manager");
 c.push_back(fs::current_path()/"src"/"lsm-manager");c.push_back(fs::path(root)/"src"/"lsm-manager");
 for(auto&p:c){std::error_code ec;auto n=fs::weakly_canonical(p,ec);if(fs::exists(n/"index.html"))return n.string();}
 return (fs::path(root)/"ui").string();
}
std::string vm_state_name(lsm::core::VmState s){
 using namespace lsm::core;switch(s){case VmState::NotInstalled:return "not_installed";case VmState::Stopped:return "stopped";
 case VmState::Starting:return "starting";case VmState::Booting:return "booting";case VmState::WaitingForGuest:return "waiting_for_guest";
 case VmState::Ready:return "ready";case VmState::Paused:return "paused";case VmState::Stopping:return "stopping";case VmState::Crashed:return "crashed";}return "stopped";
}
struct Settings{
 uint32_t cpus=6,ram_mb=8192;std::string ui_scale="auto";bool idle_shutdown=false,auto_start=false;
 std::string display_mode="window"; // window=rootless apps, desktop=full macOS desktop
 std::string rootless_backend="auto"; // auto, x11, wayland (native)
 std::string rootless_scale="auto"; // auto (host monitor DPI) or manual multiplier
 std::string guest_performance="balanced"; // off, balanced, performance (guest visual effects)
 bool cpu_pinning=true; // pin QEMU vCPU threads to host cores (rootless FPS)
 std::string current_vm; // imported VM chosen in setup; empty = env/default
 std::vector<std::string> preserved_lines; // unknown keys/comments from newer/older versions
};
struct InstallJob{
 std::mutex mu;int job=0;bool running=false,done=false,ok=false,opens=true;int percent=0;std::string stage,file,error,vm_name;
 std::vector<lsm::runtime::AppBundleInfo> apps;
};
struct ExportJob{
 std::mutex mu;bool active=false,running=false,failed=false,ready=false;
 int64_t started=0;std::string title,detail,error,vm_name,dest_dir;
};
struct ImportJob{
 std::mutex mu;bool active=false,running=false,failed=false,ready=false,resumable=false;
 int stage_index=1;int percent=-1;int64_t started=0,stage_started=0;
 uint64_t bytes_done=0,bytes_total=0;
 bool input_locked=false,qemu_visible=false;
 std::string state="idle",stage="preflight",title,detail,error,vm_name,dest_dir,source_kind;
 std::string os_kind,resume_hint;
};
struct Daemon{
 std::string root,ui_dir;
 lsm::core::VmManager vm;lsm::core::VmConfig cfg;
 lsm::runtime::Provisioner provisioner;lsm::runtime::Updater updater;
 std::string bridge_vm_name; // VM whose guest agent owns the bridge/rootless windows
 lsm::compositor::RootlessCompositor compositor;lsm::services::ClipboardBridge clipboard;lsm::services::WasapiAudioBridge audio;
 lsm::runtime::GuestBridge bridge;std::unique_ptr<lsm::runtime::WebDavServer> webdav;
 Settings settings;InstallJob install;ImportJob import_job;std::thread import_thread;ExportJob export_job;std::thread export_thread;
 std::atomic<int> next_job{1};
 std::atomic<bool> input_send_warned{false}; // item 290: name bridge input loss once per episode
 lsm::runtime::HeldBridgeInput held_bridge_input; // item 300: release bridge-held keys/buttons on focus lost
 std::atomic<bool> window_action_send_warned{false}; // item 291
 std::atomic<bool> input_text_send_warned{false}; // item 291
 std::atomic<bool> rootless_visible_send_warned{false}; // item 292
 std::atomic<bool> guest_performance_send_warned{false}; // item 292
 std::atomic<bool> capture_density_send_warned{false}; // item 292
 std::recursive_mutex mu;
 // HTTP handlers run on detached threads but share cfg/settings/
 // provisioner state. Serializing handle() (and the idle tick)
 // prevents concurrent build_cfg() assignments from corrupting
 // cfg strings (measured 2026-12-12: lsmd SIGABRT in malloc
 // during a VM switch, with several handler threads in
 // build_cfg/icon_png at once).
 std::recursive_mutex state_mu;
 std::recursive_mutex cfg_mu;
 // USB passthrough: persistent selection (key -> display name),
 // devices currently added to the running QEMU (key -> qid), the
 // last attach error per key, and per-key retry backoff so a device
 // that cannot be claimed is not retried (and re-claimed from the
 // host) every tick.
 std::map<std::string,std::string> usb_selected;
 std::map<std::string,std::string> usb_attached;
 std::map<std::string,std::string> usb_dummy; // qid present in QEMU but unclaimed
 std::map<std::string,std::string> usb_errors;
 std::map<std::string,std::chrono::steady_clock::time_point> usb_retry_after;
 std::mutex usb_mu;
 std::map<std::string,std::string> shared_applied; // vm -> config hash mounted in guest
 std::map<std::string,std::chrono::steady_clock::time_point> shared_retry_after;
 std::map<std::string,int> shared_failures; // consecutive mount failures (backoff)
 std::set<std::string> shared_applying;
 std::set<std::string> secret_perm_warned; // item 260: log once per label
 std::map<std::string,std::string> dock_applied; // vm -> mode applied in guest
 std::map<std::string,std::chrono::steady_clock::time_point> dock_retry_after;
 std::map<std::string,int> dock_failures;
 std::set<std::string> dock_applying;
 std::mutex compositor_mu; // serializes ensure_compositor (tick vs HTTP)
 std::mutex desktop_window_mu; // serializes KWin desktop-window scripts
 std::atomic<int> desktop_window_script_seq{0};
 bool install_lock_active=false;
 std::chrono::steady_clock::time_point last_window_seen=std::chrono::steady_clock::now();
 explicit Daemon(std::string r):root(std::move(r)),ui_dir(find_ui_dir(root)),provisioner(root),updater(root),bridge(compositor,clipboard,audio){
   load_settings();build_cfg();bridge_vm_name=cfg.name;load_usb_selection();
   load_persisted_import_job();
 }
 fs::path config_dir()const{return fs::path(root)/"runtime"/"config";}
 void load_settings(){
   settings.preserved_lines.clear();
   std::ifstream f(config_dir()/"linux-settings.txt");std::string line;
   while(std::getline(f,line)){
     auto eq=line.find('=');
     if(eq==std::string::npos){if(!line.empty())settings.preserved_lines.push_back(line);continue;}
     std::string k=line.substr(0,eq),v=line.substr(eq+1);
     bool known=true;
     try{if(k=="cpus")settings.cpus=std::stoul(v);else if(k=="ram_mb")settings.ram_mb=std::stoul(v);
     else if(k=="ui_scale")settings.ui_scale=v;else if(k=="idle_shutdown")settings.idle_shutdown=(v=="on");
     else if(k=="auto_start")settings.auto_start=(v=="on");
     else if(k=="display_mode"&&(v=="window"||v=="desktop"))settings.display_mode=v;
     else if(k=="rootless_backend"&&(v=="auto"||v=="x11"||v=="wayland"))settings.rootless_backend=v;
     else if(k=="rootless_scale"&&(v=="auto"||(std::atof(v.c_str())>=0.5&&std::atof(v.c_str())<=3)))settings.rootless_scale=v;
     else if(k=="current_vm")settings.current_vm=v;
     else if(k=="guest_performance"&&(v=="off"||v=="balanced"||v=="performance"))settings.guest_performance=v;
     else if(k=="cpu_pinning"&&(v=="on"||v=="off"))settings.cpu_pinning=(v=="on");
     else if(k=="settings_version"){}
     else known=false;}catch(...){known=false;}
     // Reinstall/update and format migration must not discard settings
     // this build does not understand.
     if(!known)settings.preserved_lines.push_back(line);
   }
 }
 // Parity item 250: the settings
 // file is read back raw after
 // the rename and only a
 // byte-identical read-back
 // (shared
 // lsm/linux_settings_answers.hpp)
 // proves the change persisted;
 // handlers withhold the success
 // claim (500) otherwise instead
 // of answering 200 for a change
 // the next daemon start would
 // silently reverse. Internal
 // callers keep following the
 // request for the session; the
 // failure is logged either way.
 bool save_settings(){
   std::error_code ec;fs::create_directories(config_dir(),ec);
   fs::path file=config_dir()/"linux-settings.txt";
   // One-time backup when migrating a pre-versioned settings file.
   if(fs::exists(file,ec)){
     std::ifstream in(file);std::string all((std::istreambuf_iterator<char>(in)),std::istreambuf_iterator<char>());
     fs::path backup=config_dir()/"linux-settings.txt.bak-before-v1";
     if(all.find("settings_version=")==std::string::npos&&!fs::exists(backup,ec))
       fs::copy_file(file,backup,ec);
   }
   std::ostringstream body;
   body<<"settings_version=1\ncpus="<<settings.cpus<<"\nram_mb="<<settings.ram_mb<<"\nui_scale="<<settings.ui_scale
     <<"\nidle_shutdown="<<(settings.idle_shutdown?"on":"off")<<"\nauto_start="<<(settings.auto_start?"on":"off")
     <<"\ndisplay_mode="<<settings.display_mode
     <<"\nrootless_backend="<<settings.rootless_backend
     <<"\nrootless_scale="<<settings.rootless_scale
     <<"\ncurrent_vm="<<settings.current_vm
     <<"\nguest_performance="<<settings.guest_performance
     <<"\ncpu_pinning="<<(settings.cpu_pinning?"on":"off")<<"\n";
   for(auto&line:settings.preserved_lines)body<<line<<"\n";
   std::string expected=body.str();
   fs::path tmp=file;tmp+=".tmp-lsm";
   {std::ofstream f(tmp,std::ios::trunc);
    if(!f){daemon_log("could not persist linux settings: cannot open "+tmp.string());return false;}
    f<<expected;
    f.close();if(!f){fs::remove(tmp,ec);daemon_log("could not persist linux settings: write failed");return false;}}
   fs::rename(tmp,file,ec);
   if(ec){fs::remove(tmp,ec);daemon_log("could not persist linux settings: "+ec.message());return false;}
   std::ifstream in(file,std::ios::binary);
   std::string read_back((std::istreambuf_iterator<char>(in)),std::istreambuf_iterator<char>());
   bool persisted=lsm::runtime::linux_settings_persisted(expected,read_back,in.good()||in.eof());
   if(!persisted)daemon_log("could not persist linux settings: read-back mismatch");
   return persisted;
 }
 void build_cfg(){
   std::lock_guard<std::recursive_mutex> cfg_lk(cfg_mu);
   cfg=lsm::core::VmConfig{};cfg.vcpus=settings.cpus;cfg.ram_mb=settings.ram_mb;
   cfg.name=(!settings.current_vm.empty()&&settings.current_vm.size()<=63&&
     settings.current_vm.front()!='-'&&settings.current_vm.front()!='.'&&
     settings.current_vm.find("..")==std::string::npos&&
     settings.current_vm.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-")==std::string::npos)
     ?settings.current_vm:lsm::core::resolve_vm_name();
   provisioner.set_vm_name(cfg.name);cfg.ssh_forward_port=lsm::core::resolve_ssh_port();cfg.agent_port=lsm::core::resolve_agent_port();
   {std::string vd=(fs::path(root)/"runtime"/"reims-ctl"/"vms"/cfg.name).string();cfg.ovmf_code_path=vd+"/OVMF_CODE.fd";cfg.ovmf_vars_path=vd+"/OVMF_VARS.fd";
    cfg.opencore_disk=vd+"/opencore.qcow2";cfg.system_disk=vd+"/disk.qcow2";cfg.qmp_socket=vd+"/qmp.sock";
    cfg.qemu_binary=root+"/runtime/reims-ctl/qemu/current/bin/qemu-system-x86_64";
    cfg.reims_rom_path=lsm::core::resolve_reims_rom_path(root);
    cfg.shared_dir=root+"/fs";cfg.log_dir=root+"/logs";}
   // Legacy VM profile: vm.toml `os = "<catalog id>"` selects the
   // verified legacy hardware (docs/LEGACY_MACOS.md): e1000 NIC
   // before Big Sur (no virtio-net driver), EHCI where xHCI input
   // is dead, std VGA instead of reims-vgpu (no legacy driver).
   // Without this a registered legacy VM boots with a dead NIC.
   // Env overrides below still win.
   {
     std::string toml=read_file(fs::path(root)/"runtime"/"reims-ctl"/"vms"/cfg.name/"vm.toml");
     std::string os_id;
     std::istringstream is(toml);std::string line;
     while(std::getline(is,line)){
       auto eq=line.find('=');if(eq==std::string::npos)continue;
       std::string k=line.substr(0,eq);
       while(!k.empty()&&(k.back()==' '||k.back()=='\t'))k.pop_back();
       if(k!="os")continue;
       std::string v=line.substr(eq+1);
       size_t b=v.find_first_not_of(" \t\"");size_t e=v.find_last_not_of(" \t\"\r");
       if(b!=std::string::npos)os_id=v.substr(b,e-b+1);
       break;
     }
     lsm::runtime::VmOsKind os_kind;
     if(!os_id.empty()&&lsm::runtime::parse_vm_os_kind(os_id,os_kind)){
       if(const auto* profile=lsm::runtime::vm_legacy_profile(os_kind)){
         cfg.nic_model=profile->nic_device;
         cfg.usb_controller=
             std::string(profile->usb_device).find("ehci")!=std::string::npos
                 ?"ehci":"xhci";
         cfg.enable_reims_vgpu=false;
         cfg.audio_backend="none";
       }
     }
   }
   // Guest resolution: vm.toml [display] resolution is the size
   // the reims window opens at (and the headless mode); the guest
   // then follows the window unless the person picked a fixed
   // size in Manager, which records LSM_AUTO_RESOLUTION=0 in
   // [extra_env] (reims-ctl passes it to QEMU; the direct VmManager
   // path below reads the same flag). Auto is the default.
   {
     std::string toml=read_file(fs::path(root)/"runtime"/"reims-ctl"/"vms"/cfg.name/"vm.toml");
     std::istringstream is(toml);std::string line;
     while(std::getline(is,line)){
       auto eq=line.find('=');if(eq==std::string::npos)continue;
       std::string k=line.substr(0,eq);
       while(!k.empty()&&(k.back()==' '||k.back()=='\t'))k.pop_back();
       std::string v=line.substr(eq+1);
       size_t b=v.find_first_not_of(" \t\"");size_t e=v.find_last_not_of(" \t\"\r");
       if(b==std::string::npos)continue;
       v=v.substr(b,e-b+1);
       if(k=="resolution"){
         unsigned w=0,h=0;char x=0;
         if(std::sscanf(v.c_str(),"%u%c%u",&w,&x,&h)==3&&x=='x'&&w>=320&&h>=200&&w<=16384&&h<=16384){
           cfg.display_width=w;cfg.display_height=h;
         }
       }else if(k=="LSM_AUTO_RESOLUTION"){
         cfg.display_auto_resolution=!(v=="0"||v=="false"||v=="no"||v=="off");
       }
     }
   }
   auto env=[&](const char* k,std::string& dst){const char*v=std::getenv(k);if(v&&*v)dst=v;};
   env("LSM_QEMU_BINARY",cfg.qemu_binary);env("LSM_SYSTEM_DISK",cfg.system_disk);env("LSM_OPENCORE_DISK",cfg.opencore_disk);
   env("LSM_OVMF_CODE",cfg.ovmf_code_path);env("LSM_OVMF_VARS",cfg.ovmf_vars_path);env("LSM_QMP_SOCKET",cfg.qmp_socket);
   env("LSM_DISPLAY",cfg.display_backend);env("LSM_AUDIO",cfg.audio_backend);
   if(const char*v=(std::getenv("LSM_GPU")?std::getenv("LSM_GPU"):(std::getenv("LSM_REIMS_VGPU")?std::getenv("LSM_REIMS_VGPU"):std::getenv("WSM_REIMS_VGPU"))))cfg.enable_reims_vgpu=std::string(v)!="0";
   if(const char*v=(std::getenv("LSM_HEADLESS")?std::getenv("LSM_HEADLESS"):std::getenv("WSM_HEADLESS")))cfg.headless=std::string(v)!="0";
   if(const char*v=std::getenv("LSM_AUTO_RESOLUTION"))cfg.display_auto_resolution=std::string(v)!="0";
   // Standard QEMU from PATH when the bundled custom QEMU is absent.
   if(!fs::exists(cfg.qemu_binary)&&has_cmd("qemu-system-x86_64"))cfg.qemu_binary="qemu-system-x86_64";
 }
 // ---- USB passthrough (see usb_devices_linux.hpp) ----
 fs::path usb_selection_file()const{return config_dir()/"usb-passthrough.txt";}
 void load_usb_selection(){
   usb_selected=lsm::runtime::usb_selection_parse(read_file(usb_selection_file()));
 }
 // Parity item 254: the save verifies
 // itself -- the selection file read back
 // raw after the rename must be the
 // serialized selection (shared
 // usb_selection_persisted), instead of
 // discarding open/write/rename failure
 // and answering attach/detach success
 // for a change the next daemon start
 // silently reversed.
 bool save_usb_selection_locked(){
   std::error_code ec;fs::create_directories(config_dir(),ec);
   fs::path file=usb_selection_file();fs::path tmp=file;tmp+=".tmp-lsm";
   std::string expected=lsm::runtime::usb_selection_serialize(usb_selected);
   {std::ofstream f(tmp,std::ios::trunc);
    if(!f)return lsm::runtime::usb_selection_persisted(expected,read_file(file));
    f<<expected;f.close();
    if(!f){fs::remove(tmp,ec);
     return lsm::runtime::usb_selection_persisted(expected,read_file(file));}}
   fs::rename(tmp,file,ec);if(ec)fs::remove(tmp,ec);
   return lsm::runtime::usb_selection_persisted(expected,read_file(file));
 }
 bool usb_qmp(const std::string& cmd,std::string& resp){
   build_cfg();
   lsm::core::QmpUnixClient qmp(cfg.qmp_socket);
   return qmp.execute(cmd,resp,5000);
 }
 bool usb_vm_running(){
   std::string resp;
   return usb_qmp("{\"execute\":\"query-status\"}",resp);
 }
 // Reconcile usb_attached with the running QEMU (lsmd may have been
 // restarted while the guest kept the device). HMP "info usb" lists
 // each usb-host device with its id.
 void usb_reconcile_locked(){
   std::string resp;
   if(!usb_qmp("{\"execute\":\"human-monitor-command\",\"arguments\":{\"command-line\":\"info usb\"}}",resp)){
     usb_attached.clear();usb_dummy.clear();return;
   }
   auto devices=lsm::runtime::enumerate_usb_devices();
   std::map<std::string,std::string> now,dummy;
   for(auto&[key,name]:usb_selected){
     (void)name;std::string qid=lsm::runtime::usb_qid_for_key(key);
     double speed=0;
     for(auto&d:devices)if(lsm::runtime::usb_key_matches_device(key,d))
       speed=lsm::runtime::usb_speed_mbps(d.speed);
     auto entry=lsm::runtime::usb_info_usb_entry(resp,qid,speed);
     if(entry.claimed)now[key]=qid;
     else if(entry.present)dummy[key]=qid; // unclaimed dummy, not attached
   }
   usb_attached=now;usb_dummy=dummy;
 }
 std::string usb_selection_key_for(const lsm::runtime::UsbHostDevice& d){
   for(auto&[key,name]:usb_selected){(void)name;
     if(lsm::runtime::usb_key_matches_device(key,d))return key;}
   return d.key;
 }
 bool usb_attach_device_locked(const lsm::runtime::UsbHostDevice& d_in,std::string& err){
   std::string sel_key=usb_selection_key_for(d_in);
   std::string qid=lsm::runtime::usb_qid_for_key(sel_key);
   if(usb_attached.count(sel_key))return true;
   // Re-enumerate immediately before device_add: bus/address are
   // recycled on replug, and attaching whatever now sits at the old
   // address would hand the guest the wrong device.
   lsm::runtime::UsbHostDevice d;
   bool still=false;
   for(auto&cur:lsm::runtime::enumerate_usb_devices())
     if(cur.sysfs_name==d_in.sysfs_name&&
        lsm::runtime::usb_key_matches_device(sel_key,cur)){d=cur;still=true;break;}
   if(!still){err="USB device disappeared before it could be connected.";usb_errors[sel_key]=err;return false;}
   if(!d.writable){
     err="No permission to open this USB device. Use 'Allow USB access' in LSM Manager "
         "(or run: lsm usb grant-permission), then reconnect the device.";
     usb_errors[sel_key]=err;return false;
   }
   // An unclaimed dummy with our id blocks device_add; remove it so
   // this attempt can claim for real. It never reached the guest.
   if(usb_dummy.count(sel_key)){
     std::string ignored;
     usb_qmp("{\"execute\":\"device_del\",\"arguments\":{\"id\":\""+qid+"\"}}",ignored);
     usb_dummy.erase(sel_key);
     std::this_thread::sleep_for(std::chrono::milliseconds(200));
   }
   std::string cmd="{\"execute\":\"device_add\",\"arguments\":{\"driver\":\"usb-host\","
     "\"bus\":\"xhci.0\",\"id\":\""+qid+"\",\"hostbus\":"+std::to_string(d.bus)+
     ",\"hostaddr\":"+std::to_string(d.address)+
     ",\"vendorid\":"+std::to_string(d.vendor)+
     ",\"productid\":"+std::to_string(d.product)+"}}";
   std::string resp;
   if(usb_qmp(cmd,resp)){
     // device_add also succeeds when libusb cannot claim the device
     // (QEMU then waits as a dummy 1.5 Mb/s device; measured on Arch
     // with a root-owned /dev/bus/usb node). Verify the claim by
     // polling: host driver detached AND info usb speed matches the
     // host speed. A fixed 300 ms wait both missed slow claims
     // (removing a working attach) and accepted driverless dummies.
     bool claimed=false;
     for(int i=0;i<20&&!claimed;++i){
       std::this_thread::sleep_for(std::chrono::milliseconds(100));
       if(lsm::runtime::usb_host_driver_bound(d.sysfs_name))continue;
       std::string info;
       if(!usb_qmp("{\"execute\":\"human-monitor-command\",\"arguments\":{\"command-line\":\"info usb\"}}",info))
         continue;
       claimed=lsm::runtime::usb_info_usb_entry(
         info,qid,lsm::runtime::usb_speed_mbps(d.speed)).claimed;
     }
     if(!claimed){
       std::string ignored;
       usb_qmp("{\"execute\":\"device_del\",\"arguments\":{\"id\":\""+qid+"\"}}",ignored);
       err="QEMU could not claim the device (the Linux driver is still bound). "
           "This is usually permission: use 'Allow USB access' in LSM Manager "
           "(or: lsm usb grant-permission), then reconnect the device.";
       usb_errors[sel_key]=err;return false;
     }
     usb_attached[sel_key]=qid;usb_errors.erase(sel_key);
     daemon_log("usb: attached "+sel_key+" ("+d.name+") to macOS");
     return true;
   }
   err=resp.empty()?"macOS/QEMU is not running":resp;
   if(err.find("permission")!=std::string::npos||err.find("Permission")!=std::string::npos||
      err.find("LIBUSB_ERROR_ACCESS")!=std::string::npos)
     err+=" — use 'Allow USB access' in LSM Manager (or: lsm usb grant-permission), then reconnect the device.";
   usb_errors[sel_key]=err;
   return false;
 }
 bool usb_detach_key_locked(const std::string& key,std::string& err){
   auto it=usb_attached.find(key);
   if(it==usb_attached.end())return true;
   std::string resp;
   bool ok=usb_qmp("{\"execute\":\"device_del\",\"arguments\":{\"id\":\""+it->second+"\"}}",resp);
   // Device already gone from QEMU (unplugged, VM restarted) is the
   // desired end state, not an error worth keeping the selection for.
   if(ok||resp.find("not found")!=std::string::npos||resp.empty()){
     usb_attached.erase(it);usb_dummy.erase(key);usb_errors.erase(key);
     daemon_log("usb: detached "+key+" from macOS");
     return true;
   }
   err=resp;return false;
 }
 // Periodic: attach selected devices that are present (VM start,
 // replug), clean up after unplug. Never touches unselected devices.
 void usb_tick(){
   std::lock_guard<std::mutex> lk(usb_mu);
   if(usb_selected.empty())return;
   if(!usb_vm_running()){usb_attached.clear();return;}
   usb_reconcile_locked();
   auto devices=lsm::runtime::enumerate_usb_devices();
   auto now=std::chrono::steady_clock::now();
   for(auto&[key,name]:usb_selected){
     (void)name;
     const lsm::runtime::UsbHostDevice* found=nullptr;
     for(auto&d:devices)if(lsm::runtime::usb_key_matches_device(key,d)){found=&d;break;}
     if(!found){
       if(usb_attached.count(key)){std::string err;usb_detach_key_locked(key,err);}
       continue;
     }
     if(usb_attached.count(key))continue;
     auto retry=usb_retry_after.find(key);
     if(retry!=usb_retry_after.end()&&now<retry->second)continue;
     std::string err;
     if(!usb_attach_device_locked(*found,err))
       usb_retry_after[key]=now+std::chrono::seconds(30);
   }
 }
 std::string usb_devices_json(){
   std::lock_guard<std::mutex> lk(usb_mu);
   bool running=usb_vm_running();
   if(running)usb_reconcile_locked();else usb_attached.clear();
   auto devices=lsm::runtime::enumerate_usb_devices();
   std::vector<lsm::runtime::UsbDeviceAnswer> rows;
   bool any_unwritable_selected=false;
   for(auto&d:devices){
     std::string sel_key=usb_selection_key_for(d);
     bool selected=usb_selected.count(sel_key)!=0;
     if(selected&&!d.writable)any_unwritable_selected=true;
     lsm::runtime::UsbDeviceAnswer row;
     row.bus=d.bus;row.address=d.address;
     row.vendor=d.vendor;row.product=d.product;
     row.kind=d.kind;row.name=d.name;
     row.manufacturer=d.manufacturer;
     row.serial=d.serial;row.speed=d.speed;
     row.port=d.sysfs_name;row.key=d.key;
     row.writable=d.writable;row.selected=selected;
     row.attached=usb_attached.count(sel_key)!=0;
     auto e=usb_errors.find(sel_key);
     if(e!=usb_errors.end()){row.has_error=true;row.error=e->second;}
     rows.push_back(std::move(row));
   }
   // Selected devices that are not plugged in right now stay visible
   // so the user can see (and remove) the remembered selection.
   for(auto&[key,name]:usb_selected){
     bool present=false;for(auto&d:devices)if(lsm::runtime::usb_key_matches_device(key,d))present=true;
     if(present)continue;
     lsm::runtime::UsbDeviceAnswer row;
     row.vendor=lsm::runtime::usb_parse_hex(key.substr(0,4));
     row.product=lsm::runtime::usb_parse_hex(key.substr(5,4));
     row.kind="other";row.name=name;row.key=key;
     row.selected=true;row.present=false;
     rows.push_back(std::move(row));
   }
   return lsm::runtime::usb_devices_json(
       running,rows,any_unwritable_selected);
 }
 // Resolve an attach/detach request body to a device: the persistent
 // key, "vvvv:pppp", "bus:address", or the legacy
 // "<bus> <address> <product> [vendor]" form.
 bool usb_resolve(const std::string& body,lsm::runtime::UsbHostDevice& out,std::string& err){
   std::string want=lsm::runtime::usb_body_selector(body); // parity item 141
   auto devices=lsm::runtime::enumerate_usb_devices();
   for(auto&d:devices)if(d.key==want||lsm::runtime::usb_key_matches_device(want,d)){out=d;return true;}
   // Selected-but-absent device (detach): synthesize from the key.
   if(usb_selected.count(want)){
     out=lsm::runtime::UsbHostDevice{};
     out.vendor=lsm::runtime::usb_parse_hex(want.substr(0,4));
     out.product=lsm::runtime::usb_parse_hex(want.substr(5,4));
     out.key=want;out.qid=lsm::runtime::usb_qid_for_key(want);
     out.name=usb_selected[want];return true;
   }
   std::vector<const lsm::runtime::UsbHostDevice*> matches;
   for(auto&d:devices){
     std::string vp=lsm::runtime::usb_hex4(d.vendor)+":"+lsm::runtime::usb_hex4(d.product);
     std::string ba=std::to_string(d.bus)+":"+std::to_string(d.address);
     if(want==vp||want==ba)matches.push_back(&d);
   }
   if(matches.size()==1){out=*matches[0];return true;}
   if(matches.size()>1){err=lsm::runtime::usb_ambiguous_error(want);return false;}
   // Shared with Windows (parity item 170);
   // the legacy reading and bytes are unchanged.
   lsm::runtime::UsbLegacySelector legacy;
   if(lsm::runtime::usb_legacy_selector_parse(want,legacy)){
     for(auto&d:devices)
       if(d.bus==legacy.bus&&d.address==legacy.address&&d.product==legacy.product&&d.vendor==legacy.vendor){out=d;return true;}
   }
   err=lsm::runtime::usb_not_found_error(want);
   return false;
 }
 std::string usb_attach(const std::string& body,int& code){
   std::lock_guard<std::mutex> lk(usb_mu);
   lsm::runtime::UsbHostDevice d;std::string err;
   if(!usb_resolve(body,d,err)){code=lsm::runtime::kUsbResolveFailureHttpCode;return lsm::runtime::usb_error_json(err);}
   if(d.bus==0){code=lsm::runtime::kUsbNotPluggedInHttpCode;return lsm::runtime::usb_error_json(lsm::runtime::kUsbNotPluggedInError);}
   std::string name=d.manufacturer.empty()?d.name:(d.name.empty()?d.manufacturer:d.manufacturer+" "+d.name);
   std::string sel_key=usb_selection_key_for(d);
   auto prior=usb_selected.find(sel_key);
   bool had_prior=prior!=usb_selected.end();
   std::string prior_name=had_prior?prior->second:"";
   usb_selected[sel_key]=name;
   if(!save_usb_selection_locked()){
     // Parity item 254: not persisted, not
     // selected -- roll back and name the
     // failure instead of the pending/
     // attached success the next start
     // would undo.
     if(had_prior)usb_selected[sel_key]=prior_name;
     else usb_selected.erase(sel_key);
     code=lsm::runtime::kUsbSelectionPersistFailureHttpCode;
     return lsm::runtime::usb_error_json(
       lsm::runtime::kUsbSelectionPersistError);
   }
   usb_retry_after.erase(sel_key);
   if(!usb_vm_running())
     return lsm::runtime::usb_attach_pending_json();
   usb_reconcile_locked();
   if(usb_attach_device_locked(d,err))
     return lsm::runtime::usb_attach_attached_json();
   code=409;
   return lsm::runtime::usb_error_json(lsm::runtime::usb_attach_failure_error(
     err+" LSM will keep retrying while macOS is running."));
 }
 std::string usb_detach(const std::string& body,int& code){
   std::lock_guard<std::mutex> lk(usb_mu);
   lsm::runtime::UsbHostDevice d;std::string err;
   if(!usb_resolve(body,d,err)){code=lsm::runtime::kUsbResolveFailureHttpCode;return lsm::runtime::usb_error_json(err);}
   std::string sel_key=usb_selection_key_for(d);
   auto prior=usb_selected.find(sel_key);
   bool had_prior=prior!=usb_selected.end();
   std::string prior_name=had_prior?prior->second:"";
   usb_selected.erase(sel_key);
   if(!save_usb_selection_locked()){
     // Parity item 254: the forget did not
     // persist; keep the selection (and the
     // device) as persisted and name the
     // failure, instead of a detached
     // success the next start resurrects.
     // Rolling back also keeps an absent
     // device resolvable for a retry.
     if(had_prior)usb_selected[sel_key]=prior_name;
     code=lsm::runtime::kUsbSelectionPersistFailureHttpCode;
     return lsm::runtime::usb_error_json(
       lsm::runtime::kUsbSelectionPersistError);
   }
   usb_retry_after.erase(sel_key);usb_errors.erase(sel_key);
   if(usb_vm_running())usb_reconcile_locked();
   if(!usb_detach_key_locked(sel_key,err)){code=409;return lsm::runtime::usb_error_json(lsm::runtime::usb_detach_failure_error(err));}
   return lsm::runtime::usb_detach_success_json();
 }
 // Install udev rules for the selected devices via pkexec (one GUI
 // password prompt; never silent). The rule grants the seat user an
 // ACL on exactly the selected vendor:product pairs.
 std::string usb_grant_permission(int& code){
   std::string rules;
   {std::lock_guard<std::mutex> lk(usb_mu);
    if(usb_selected.empty()){code=409;return err_json("Select a USB device first, then allow access for it.");}
    rules=lsm::runtime::usb_udev_rules(usb_selected);}
   // lsmd may have been started outside the graphical session
   // (SSH/detached): without DISPLAY pkexec falls back to a textual
   // agent on /dev/tty, which a daemon does not have.  Recover the
   // session environment right before asking, so the desktop polkit
   // agent shows the password prompt.
   recover_graphical_env();
   std::string askpass=lsm::runtime::find_graphical_askpass();
   auto candidates=lsm::runtime::usb_permission_argv_candidates(
     "", "", has_cmd("pkexec"), has_cmd("sudo"), askpass);
   if(candidates.empty()){code=409;return err_json(
     "pkexec is not available. Run 'lsm usb grant-permission' in a terminal instead.");}
   std::error_code ec;fs::create_directories(config_dir(),ec);
   fs::path staged=config_dir()/"70-lsm-usb-passthrough.rules";
   {std::ofstream f(staged,std::ios::trunc);f<<rules;if(!f){code=500;return err_json("Could not stage the udev rule.");}}
   std::string script="install -m 0644 \"$1\" /etc/udev/rules.d/70-lsm-usb-passthrough.rules && "
     "udevadm control --reload-rules && udevadm trigger --subsystem-match=usb --action=change";
   candidates=lsm::runtime::usb_permission_argv_candidates(
     staged.string(), script, has_cmd("pkexec"), has_cmd("sudo"), askpass);
   if(!askpass.empty())::setenv("SUDO_ASKPASS",askpass.c_str(),1);
   std::string out;int rc=1;
   for(size_t i=0;i<candidates.size();++i){
     rc=run_argv(candidates[i],&out);
     if(rc==0)break;
     // Only the textual-agent failure (detached session) retries via
     // sudo askpass; a cancelled prompt stays cancelled.
     if(!lsm::runtime::usb_permission_textual_agent_failure(out))break;
   }
   if(rc!=0){code=409;return err_json("Installing the USB permission rule failed or was cancelled: "+out);}
   daemon_log("usb: udev permission rule installed for selected devices");
   return ok_json(true,",\"message\":\"USB access allowed for the selected devices. "
     "If a device still cannot connect, unplug and replug it.\"");
 }
 bool vm_exists()const{return fs::exists(cfg.system_disk);}
 // Parity item 260: re-tighten an
 // existing token too (it was never
 // re-checked), verify a new one,
 // and log the shared line once per
 // label instead of discarding the
 // chmod result. Never the token.
 void tighten_token(const fs::path& p,const std::string& label){
   std::string log=lsm::runtime::secret_permissions_log(
     label+" share token",
     lsm::runtime::tighten_secret_path(p,0600));
   if(!log.empty()&&secret_perm_warned.insert(label).second)
     daemon_log(log);
 }
 std::string webdav_token(){
   fs::path p=config_dir()/"webdav-token.txt";std::string t=read_file(p);
   while(!t.empty()&&(t.back()=='\n'||t.back()=='\r'||t.back()==' '))t.pop_back();
   if(t.size()>=16){tighten_token(p,"WebDAV");return t;}
   std::random_device rd;std::ostringstream o;for(int i=0;i<4;++i)o<<std::hex<<rd();t=o.str();
   std::error_code ec;fs::create_directories(config_dir(),ec);
   {std::ofstream f(p,std::ios::trunc);f<<t<<"\n";f.close();}
   tighten_token(p,"WebDAV");
   // Parity item 255: a token that never landed is
   // regenerated at the next start, silently killing the
   // guest mount; log the shared line (never the token).
   std::string saved=read_file(p);
   while(!saved.empty()&&(saved.back()=='\n'||saved.back()=='\r'||saved.back()==' '))saved.pop_back();
   std::string log=lsm::runtime::share_token_persist_log(
     "WebDAV",lsm::runtime::internal_save_readback_matches(t,saved));
   if(!log.empty())daemon_log(log);
   return t;
 }
 void daemon_log(const std::string& line){
   std::error_code ec;fs::create_directories(fs::path(root)/"logs",ec);
   std::ofstream f(fs::path(root)/"logs"/"lsmd.log",std::ios::app);
   if(f)f<<line<<"\n";
   std::cerr<<"[lsmd] "<<line<<"\n";
 }
 void recover_graphical_env(){
   // lsmd is often detached from the graphical session (no DISPLAY), which
   // used to leave the rootless compositor unstarted forever and made
   // pkexec fall back to a textual agent on a nonexistent /dev/tty.
   lsm::runtime::recover_graphical_session_env();
 }
 // Parity item 290: forward a key/button over
 // the bridge, naming a connected failure once
 // per episode instead of dropping it silently.
 template<typename Ev>
 bool send_bridge_input(lsm::proto::MsgType type,const Ev& e){
   bool was_connected=bridge.is_connected();
   bool sent=bridge.send_frame(lsm::proto::Channel::Window,type,&e,sizeof(e));
   if(sent){input_send_warned.store(false);return true;}
   std::string warning=lsm::runtime::bridge_input_send_warning(
     sent,was_connected,input_send_warned.load());
   if(!warning.empty()){input_send_warned.store(true);daemon_log(warning);}
   return false;
 }
 // Parity item 300: host focus was lost, so the
 // releases matching bridge presses already in
 // the guest may never arrive; send them now
 // (buttons first, modifiers 0) instead of
 // leaving keys/buttons stuck there. A release
 // whose send fails is recorded again, so the
 // next focus loss retries it. Linux leave
 // events carry no destination, so moving focus
 // between our own windows also releases here
 // (unlike Windows, which can tell): audited
 // and left -- a modifier still physically held
 // re-asserts through the next event's modifier
 // mask, and a held key's repeat simply stops
 // until it is pressed again, which is the safe
 // side of the asymmetry.
 void release_held_bridge_input(){
   auto releases=held_bridge_input.take_releases();
   for(const auto& held:releases.buttons){
     lsm::proto::InputMouseButtonEvent e{};
     e.window_id=held.window_id;e.x=held.x;e.y=held.y;
     e.button=held.button;e.clicks=held.clicks;e.pressed=0;
     if(!send_bridge_input(lsm::proto::MsgType::InputMouseButton,e))
       held_bridge_input.note_button(held.window_id,held.x,held.y,
         held.button,held.clicks,true,true);
   }
   for(const auto& held:releases.keys){
     lsm::proto::InputKeyEvent e{};
     e.window_id=held.window_id;e.vk_code=held.vk_code;
     e.mac_keycode=held.mac_keycode;e.pressed=0;
     if(!send_bridge_input(lsm::proto::MsgType::InputKey,e))
       held_bridge_input.note_key(held.window_id,held.vk_code,
         held.mac_keycode,true,true);
   }
 }
 bool ensure_compositor(){
   if(settings.display_mode!="window"){
     // Desktop mode: rootless windows must not be shown, and the
     // compositor must not be (re)started behind the desktop.
     compositor.set_windows_visible(false);
     return false;
   }
   build_cfg();
   // Rootless windows belong to the bridge VM: only show them while
   // that VM is the selected one.
   compositor.set_windows_visible(bridge_vm_name==cfg.name);
   // The daemon tick and HTTP handlers both call this; concurrent
   // stop/start raced on the compositor pump thread assignment and
   // terminated the daemon on backend switch.
   std::lock_guard<std::mutex> compositor_lk(compositor_mu);
   recover_graphical_env();
   compositor.set_backend_pref(settings.rootless_backend);
   compositor.set_scale_pref(settings.rootless_scale);
   if(compositor.is_running()){
     if(compositor.started_pref()==settings.rootless_backend){compositor.refresh_windows();return true;}
     // Backend switch applies immediately: host windows are recreated on
     // the new backend from the tracked guest windows; the VM is untouched.
     daemon_log("compositor: switching rootless backend to "+settings.rootless_backend);
     compositor.stop();
   }
   bool want_wayland=settings.rootless_backend=="wayland"||
     (settings.rootless_backend=="auto"&&std::getenv("WAYLAND_DISPLAY")&&
      *std::getenv("WAYLAND_DISPLAY"));
   if(!want_wayland&&!std::getenv("DISPLAY")){
     daemon_log("compositor: no DISPLAY/Xwayland found; rootless windows cannot be shown yet");
     return false;
   }
   if(want_wayland&&!std::getenv("WAYLAND_DISPLAY")&&!std::getenv("DISPLAY")){
     daemon_log("compositor: no Wayland or X11 display found; rootless windows cannot be shown yet");
     return false;
   }
   lsm::compositor::InputCallbacks cb;
   // Parity item 300: record landed bridge
   // presses so focus lost can release them in
   // the guest (release_held_bridge_input).
   cb.on_key=[this](const lsm::proto::InputKeyEvent& e){
     bool sent=send_bridge_input(lsm::proto::MsgType::InputKey,e);
     held_bridge_input.note_key(e.window_id,e.vk_code,e.mac_keycode,e.pressed!=0,sent);};
   cb.on_mouse_move=[this](const lsm::proto::InputMouseMoveEvent& e){
     held_bridge_input.note_pointer_move(e.x,e.y);
     bridge.send_frame(lsm::proto::Channel::Window,lsm::proto::MsgType::InputMouseMove,&e,sizeof(e));};
   cb.on_mouse_button=[this](const lsm::proto::InputMouseButtonEvent& e){
     bool sent=send_bridge_input(lsm::proto::MsgType::InputMouseButton,e);
     held_bridge_input.note_button(e.window_id,e.x,e.y,e.button,e.clicks,e.pressed!=0,sent);};
   cb.on_scroll=[this](const lsm::proto::InputScrollEvent& e){bridge.send_frame(lsm::proto::Channel::Window,lsm::proto::MsgType::InputScroll,&e,sizeof(e));};
   // Parity item 291: name a connected discrete
   // window-action send failure once per episode;
   // move/resize/focus stay best-effort.
   cb.on_window_action=[this](const lsm::proto::WindowActionEvent& e){
     bool was_connected=bridge.is_connected();
     bool sent=bridge.send_frame(lsm::proto::Channel::Window,lsm::proto::MsgType::WindowAction,&e,sizeof(e));
     if(sent){window_action_send_warned.store(false);return;}
     std::string warning=lsm::runtime::bridge_window_action_send_warning(
       sent,was_connected,window_action_send_warned.load(),e.action);
     if(!warning.empty()){window_action_send_warned.store(true);daemon_log(warning);}};
   cb.on_focus_lost=[this](uint64_t){release_held_bridge_input();}; // item 300
   // Parity item 291: committed IME text is not
   // superseded by the next event; name a
   // connected send failure once per episode
   // (the text itself is never logged).
   cb.on_input_text=[this](uint64_t,const std::string& text){
     bool was_connected=bridge.is_connected();
     bool sent=bridge.send_frame(lsm::proto::Channel::Window,lsm::proto::MsgType::InputText,
                       text.data(),static_cast<uint32_t>(text.size()));
     if(sent){input_text_send_warned.store(false);return;}
     std::string warning=lsm::runtime::bridge_input_text_send_warning(
       sent,was_connected,input_text_send_warned.load());
     if(!warning.empty()){input_text_send_warned.store(true);daemon_log(warning);}};
   std::string err;
   if(!compositor.start(cb,err)){
     daemon_log("compositor start failed: "+err);
     return false;
   }
   daemon_log("compositor started: backend="+compositor.active_backend()+
     " pref="+settings.rootless_backend+
     (compositor.backend_note().empty()?"":" ("+compositor.backend_note()+")"));
   return true;
 }
 // A VM window appearing must never take the keyboard from the
 // person's current window (user instruction 2026-12-10; it
 // interrupted work on every VM start). The runtime window is
 // created not-focusable and grabs the keyboard only while
 // focused (lsm-window-focus-resolution.patch), but KWin still
 // activates a newly mapped X11 window. This persistent KWin
 // script remembers the last non-VM window the person activated
 // and hands activation straight back when a VM window they have
 // not seen before activates itself. A VM window already known
 // (the person clicking it, or LSM's explicit macOS Desktop
 // press) activates normally. Installed once and re-checked on
 // the tick so a KWin restart gets it back; never reloaded while
 // loaded, which would forget the person's window.
 void ensure_no_focus_steal(){
   const char* qdbus=has_cmd("qdbus6")?"qdbus6":(has_cmd("qdbus")?"qdbus":nullptr);
   if(!qdbus)return;
   if(!std::getenv("DBUS_SESSION_BUS_ADDRESS")){
     std::string bus="unix:path=/run/user/"+
       std::to_string(static_cast<long long>(::getuid()))+"/bus";
     ::setenv("DBUS_SESSION_BUS_ADDRESS",bus.c_str(),0);
   }
   std::string out;
   if(run_argv({qdbus,"org.kde.KWin","/Scripting",
                "org.kde.kwin.Scripting.isScriptLoaded",
                "lsm-no-focus-steal"},&out)==0&&
      out.find("true")!=std::string::npos)return;
   std::error_code ec;
   fs::path dir=fs::path(root)/"runtime"/"config";
   fs::create_directories(dir,ec);
   fs::path script=dir/"lsm-kwin-no-focus-steal.js";
   {std::ofstream f(script,std::ios::trunc);
    // A VM window's first activation shortly after it appears is
    // the compositor handing it the keyboard (X11 activates
    // before windowAdded, Wayland after it; both measured
    // 2026-12-10), so hand it back. Later activations -- the
    // person clicking it, LSM's explicit macOS Desktop press --
    // are theirs. The explicit press also re-activates after
    // this window, in case its first activation was the one
    // handed back (activate_desktop_explicit).
    f<<"let lsmPrev = null; const lsmAddedAt = new Map();\n"
     <<"for (const w of workspace.windowList())"
       " if (w.resourceClass === 'reims-vgpu') lsmAddedAt.set(w, 0);\n"
     <<"workspace.windowAdded.connect(function(w){"
       " if (w.resourceClass === 'reims-vgpu' && !lsmAddedAt.has(w))"
       " lsmAddedAt.set(w, Date.now()); });\n"
     <<"workspace.windowActivated.connect(function(w){\n"
     <<"  if (!w) return;\n"
     <<"  if (w.resourceClass !== 'reims-vgpu') { lsmPrev = w; return; }\n"
     <<"  const at = lsmAddedAt.get(w);\n"
     <<"  if (at === undefined || (at > 0 && Date.now() - at < 3000)) {"
       " lsmAddedAt.set(w, 0);"
       " if (lsmPrev && !lsmPrev.minimized)"
       " workspace.activeWindow = lsmPrev; }\n"
     <<"});\n";}
   out.clear();
   if(run_argv({qdbus,"org.kde.KWin","/Scripting",
                "org.kde.kwin.Scripting.loadScript",
                script.string(),"lsm-no-focus-steal"},&out)!=0)return;
   while(!out.empty()&&(out.back()=='\n'||out.back()=='\r'||out.back()==' '))
     out.pop_back();
   run_argv({qdbus,"org.kde.KWin","/Scripting/Script"+out,
             "org.kde.kwin.Script.run"});
 }
 // Install-time physical-input lock (KWin): while an install drives
 // a VM through QMP, the QEMU window is visible for watching but
 // must not take keyboard focus from the person's work. This script
 // hands activation straight back whenever a VM window activates;
 // QMP automation is unaffected (it bypasses the host window). The
 // Golden Gate driver additionally attaches no mouse/tablet device,
 // so pointer input cannot reach that guest at all. Removed when
 // the job ends, restoring normal display_mode behaviour.
 void ensure_install_input_lock(bool want){
   if(want==install_lock_active)return;
   const char* qdbus=has_cmd("qdbus6")?"qdbus6":(has_cmd("qdbus")?"qdbus":nullptr);
   if(!qdbus){install_lock_active=want;return;}
   if(!std::getenv("DBUS_SESSION_BUS_ADDRESS")){
     std::string bus="unix:path=/run/user/"+
       std::to_string(static_cast<long long>(::getuid()))+"/bus";
     ::setenv("DBUS_SESSION_BUS_ADDRESS",bus.c_str(),0);
   }
   if(!want){
     run_argv({qdbus,"org.kde.KWin","/Scripting",
               "org.kde.kwin.Scripting.unloadScript","lsm-install-input-lock"});
     install_lock_active=false;
     // Back to the person's display_mode for the current VM.
     if(settings.display_mode=="window")desktop_window_set_visible(false);
     else desktop_window_set_visible(true,false);
     daemon_log("install input lock released");
     return;
   }
   std::error_code ec;
   fs::path dir=fs::path(root)/"runtime"/"config";
   fs::create_directories(dir,ec);
   fs::path script=dir/"lsm-kwin-install-input-lock.js";
   {std::ofstream f(script,std::ios::trunc);
    f<<"let lsmPrev = null;\n"
     <<"function lsmIsVm(w){ return w && (w.resourceClass === 'reims-vgpu'"
       " || w.caption.includes('Golden Gate assembly')"
       " || w.caption.startsWith('Linux Subsystem for macOS')); }\n"
     <<"workspace.windowActivated.connect(function(w){\n"
     <<"  if (!w) return;\n"
     <<"  if (!lsmIsVm(w)) { lsmPrev = w; return; }\n"
     <<"  if (lsmPrev && !lsmPrev.minimized) workspace.activeWindow = lsmPrev;\n"
     <<"});\n";}
   std::string out;
   if(run_argv({qdbus,"org.kde.KWin","/Scripting",
                "org.kde.kwin.Scripting.loadScript",
                script.string(),"lsm-install-input-lock"},&out)!=0)return;
   while(!out.empty()&&(out.back()=='\n'||out.back()=='\r'||out.back()==' '))
     out.pop_back();
   run_argv({qdbus,"org.kde.KWin","/Scripting/Script"+out,
             "org.kde.kwin.Script.run"});
   install_lock_active=true;
   daemon_log("install input lock engaged (QEMU visible, physical "
              "keyboard focus locked out)");
 }
 bool install_job_running(){
   if(provisioner.busy())return true;
   std::lock_guard<std::mutex> lk(import_job.mu);
   return import_job.running&&import_job.input_locked;
 }
 void start_services(){
   std::error_code ec;fs::create_directories(fs::path(root)/"logs",ec);fs::create_directories(fs::path(root)/"fs"/"Applications",ec);
   build_cfg();lsm::runtime::migrate_legacy_app_registry(root,cfg.name);
   std::string err;
   compositor.set_windows_visible(settings.display_mode=="window");
   ensure_no_focus_steal();
   ensure_compositor();
   // Parity item 290: name a connected clipboard
   // send failure (text never logged); copying
   // while disconnected stays a silent no-op.
   // Parity item 294: name a clipboard monitor
   // or audio bridge that never started instead
   // of discarding the start results.
   {std::string warning=lsm::runtime::clipboard_monitor_start_warning(
     clipboard.start([this](const std::string& text){
     bool was_connected=bridge.is_connected();
     bool sent=bridge.send_frame(lsm::proto::Channel::Clipboard,lsm::proto::MsgType::ClipboardData,text.data(),static_cast<uint32_t>(text.size()));
     std::string warning=lsm::runtime::host_clipboard_send_warning(sent,was_connected);
     if(!warning.empty())daemon_log(warning);
   }));
    if(!warning.empty())daemon_log(warning);}
   {std::string warning=lsm::runtime::audio_bridge_start_warning(
     audio.initialize(48000,2));
    if(!warning.empty())daemon_log(warning);}
   bridge.start("127.0.0.1",cfg.agent_port);
   webdav=std::make_unique<lsm::runtime::WebDavServer>(lsm::core::resolve_webdav_port(),webdav_token());
   if(fs::exists(config_dir()/"share-off"))webdav->set_enabled(false);
   if(!webdav->start(err))std::cerr<<"[lsmd] webdav: "<<err<<"\n";
   {std::error_code ec2;
    for(auto&e:fs::directory_iterator(
          fs::path(root)/"runtime"/"reims-ctl"/"vms",ec2)){
      std::string n=e.path().filename().string();
      if(e.is_directory(ec2)&&!n.empty()&&n.size()<=63&&
         n.find_first_not_of(
           "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-")
           ==std::string::npos)
        refresh_webdav_shares(n);
    }}
 }
 std::string apps_json(const std::string& name){
   std::lock_guard<std::recursive_mutex> lk(mu);auto reg=apps_for(name);reg.load();return reg.to_json();
 }
 std::string apps_status_json(const std::string& name){
   build_cfg();
   std::lock_guard<std::recursive_mutex> lk(mu);auto reg=apps_for(name);reg.load();
   // Shared with the Windows daemon; the JSON is byte-identical to
   // what this daemon returned before (asserted in
   // tests/lsm_guest_app_sync_tests.cpp).
   return lsm::runtime::apps_library_status_json(
       reg,name,name==cfg.name,bridge_for(name));
 }
 std::string icon_png(const std::string& name,const std::string& id){
   lsm::runtime::AppBundleInfo info;bool found=false;
   auto reg=apps_for(name);
   {std::lock_guard<std::recursive_mutex> lk(mu);reg.load();found=reg.find(id,info);}
   fs::path out=fs::path(reg.icon_cache_dir())/(id+".png");
   // Parity item 272: an empty icon source is no
   // source; fall through to the cached PNG instead
   // of serving the empty file under its name.
   if(found&&lsm::runtime::app_icon_cache_usable(info.icon_path)){
     if(fs::path(info.icon_path).extension()==".png")return read_file(info.icon_path);
     // Parity item 270: rebuild a missing/empty/stale
     // cached PNG from the current .icns source (the
     // shared item 201 freshness decision the Windows
     // .ico cache uses), not only a missing one -- a
     // refreshed .icns used to leave the first
     // conversion's PNG served forever.
     // Parity item 269: a failed conversion is logged by
     // name; the answer bytes/status are unchanged.
     if(lsm::runtime::app_icon_cache_refresh_needed(out.string(),info.icon_path)){
       bool converted=lsm::runtime::convert_icns_to_ico(info.icon_path,out.string());
       std::string warning=lsm::runtime::app_icon_cache_warning(info.name,
         lsm::runtime::app_icon_cache_warm(true,converted,
           lsm::runtime::app_icon_cache_usable(out.string())));
       if(!warning.empty())daemon_log(warning);
     }
   }
   return read_file(out);
 }
 bool add_hostfwds(){
   build_cfg();
   lsm::core::QmpUnixClient qmp(cfg.qmp_socket);std::string resp;
   if(!qmp.execute("{\"execute\":\"query-status\"}",resp,1500))return false;
   // reims-ctl only forwards SSH when configured at create/set time and has
   // no guest-agent forward option. Add both loopback forwards to the
   // running user-netdev through QMP; duplicates are harmless errors.
   // Measured 2026-12-06: vm/start without this left the agent unreachable
   // (only SSH forwarded) until a manual hostfwd_add.
   auto hostfwd=[&](int host_port,int guest_port){
     std::string cmd="{\"execute\":\"human-monitor-command\",\"arguments\":{\"command-line\":\"hostfwd_add net0 tcp:127.0.0.1:"
       +std::to_string(host_port)+"-:"+std::to_string(guest_port)+"\"}}";
     qmp.execute(cmd,resp,1500);
   };
   hostfwd(cfg.ssh_forward_port,22);
   hostfwd(cfg.agent_port,4445);
   return true;
 }
 bool ensure_hostfwds(int seconds=20){
   for(int i=0;i<seconds;++i){
     if(add_hostfwds())return true;
     std::this_thread::sleep_for(std::chrono::seconds(1));
   }
   return add_hostfwds();
 }
 void wake_vm_best_effort(){
   build_cfg();
   lsm::core::QmpUnixClient qmp(cfg.qmp_socket);std::string resp;
   qmp.execute("{\"execute\":\"cont\"}",resp,1500);
   qmp.execute("{\"execute\":\"system_wakeup\"}",resp,1500);
   add_hostfwds();
 }
 bool stop_current_vm(int timeout_s=100){
   build_cfg();
   compositor.clear_windows();
   bool reims_running=show_running(vm_show(cfg.name));
   if(reims_running){
     std::string out;
     provisioner.reims("stop "+cfg.name,&out);
     if(!wait_vm_stopped(cfg.name,timeout_s)){
       provisioner.reims("stop "+cfg.name+" --force",&out);
       if(!wait_vm_stopped(cfg.name,30))return false;
     }
   }
   // QEMU started directly by this daemon (fallback path) is not known
   // to reims-ctl; stop it through VmManager as well.
   if(vm.status().pid!=0&&!vm.stop_graceful(15000))return false;
   compositor.clear_windows();
   return true;
 }
 bool verify_guest_session(std::string& err){
   // Shared with the Windows daemon; Linux error text is unchanged
   // (asserted in tests/lsm_guest_session_tests.cpp).
   auto hs=lsm::runtime::guest_session_host_status(root,cfg.ssh_forward_port);
   return lsm::runtime::guest_session_verify(
       lsm::runtime::guest_connected_answer(bridge.is_connected(),false),hs,lsm::runtime::guest_session_user_from_env(),
       lsm::runtime::guest_session_run_capture,err);
 }
 bool send_launch_app(const lsm::runtime::AppBundleInfo& info){
   std::string payload=info.id+"\n"+info.bundle_path;
   return bridge.send_frame(lsm::proto::Channel::Control,
       lsm::proto::MsgType::LaunchApp,payload.data(),
       static_cast<uint32_t>(payload.size()));
 }
 bool launch_app(const std::string& name,const std::string& id,std::string& err,std::string& hint){
   build_cfg();
   if(name!=cfg.name){
     if(!select_vm(name,err))return false;
     build_cfg();
   }
   lsm::runtime::AppBundleInfo info;bool found=false;
   {std::lock_guard<std::recursive_mutex> lk(mu);auto reg=apps_for(name);reg.load();found=reg.find(id,info);}
   if(!found){err=lsm::runtime::app_launch_not_registered_error(name,id);return false;}
   if(bridge.is_connected()&&bridge_vm_name!=name){
     err="The guest agent is connected to "+bridge_vm_name+
         ". Stop that VM before opening apps from "+name+".";
     return false;
   }
   bridge_vm_name=name;
   settings.display_mode=vm_display_mode(cfg.name,false,settings.display_mode=="window");
   if(settings.display_mode=="window"&&!ensure_compositor()){
     err="Window mode cannot show macOS apps because no Linux display (Wayland/X11) was found for the LSM daemon. Log in to the graphical desktop, then try again.";
     return false;
   }
   wake_vm_best_effort();
   // agent_ready(), not is_connected(): QEMU hostfwd accepts TCP while
   // macOS is still booting, and cumulative frames_received stays >0
   // across VM restarts, so the old check sent the launch into the void
   // after a VM stop (measured 2026-12-08: sent, no window, agent
   // connected later with nothing opened).
   if(settings.display_mode=="window")hide_desktop_window_soon();
   if(bridge_for(name)&&bridge.agent_ready()&&send_launch_app(info))return true;

   bool running=show_running(vm_show(cfg.name));
   if(!running){
     if(lsm::runtime::app_launch_refuses_not_installed(
            running,
            lsm::runtime::vm_disks_installed(
                fs::exists(cfg.system_disk),
                fs::exists(cfg.opencore_disk)))){
       // Shared with Windows (parity item 195);
       // the refusal bytes are unchanged.
       err=lsm::runtime::app_launch_not_installed_error(info.name);
       return false;
     }
     std::string sip_err;
     if(!apply_pending_sip(cfg.name,sip_err)){
       err="Queued SIP settings could not be applied before starting "+cfg.name+": "+sip_err;
       return false;
     }
     std::string ignored;
     provisioner.reims("set "+cfg.name+" --ssh-port "+std::to_string(cfg.ssh_forward_port),&ignored);
     std::string out;
     // Always with the desktop window so Desktop/Window switching
     // never needs a VM restart; Window mode minimizes it.
     std::string args="start "+cfg.name;
     int rc=provisioner.reims(args,&out);
     if(rc!=0){
       err=lsm::runtime::app_launch_start_error(info.name,failure_detail(out,rc,"LSM runtime start"));
       return false;
     }
     compositor.clear_windows();
     if(settings.display_mode=="window")hide_desktop_window_soon();
   }
   // Wait in the background for the logged-in guest agent, then launch.
   // The shortcut/Manager click must not need a second click after boot.
   hint=lsm::runtime::app_launch_starting_hint(info.name);
   std::thread([this,info,name]{
     auto deadline=std::chrono::steady_clock::now()+std::chrono::minutes(4);
     while(std::chrono::steady_clock::now()<deadline){
       {std::lock_guard<std::recursive_mutex> state_lk(state_mu);
       build_cfg();
       if(cfg.name!=name||bridge_vm_name!=name)return; // switched away
       if(settings.display_mode=="window")ensure_compositor();
       add_hostfwds();
       if(bridge_for(name)&&bridge.agent_ready()&&send_launch_app(info)){
         daemon_log("launch_app: sent "+info.id+" after guest agent connected");
         return;
       }
       }
       std::this_thread::sleep_for(std::chrono::seconds(2));
     }
     daemon_log("launch_app: guest agent did not connect within 4 minutes for "+info.id+
                "; check auto-login and Screen Recording permission in macOS");
   }).detach();
   return true;
 }
 void install_async(const std::string& name,const std::string& path,bool builtin){
   int job=next_job++;
   {std::lock_guard<std::mutex> lk(install.mu);install.job=job;install.running=true;install.done=false;install.ok=false;install.percent=5;
    install.stage="Getting ready";install.file=fs::path(path).filename().string();install.error.clear();install.apps.clear();install.opens=!builtin;install.vm_name=name;}
   std::thread([this,name,path,builtin,job]{
     auto reg=apps_for(name);
     lsm::runtime::AppBundleInfo info;std::string err;bool ok=false;
     if(builtin){
       info.bundle_path=path;info.name=fs::path(path).stem().string();info.id=builtin_id_for_path(path);
       if(info.id.empty())info.id="local.builtin."+info.name;
       info.source="builtin";
       fs::path cached=fs::path(reg.icon_cache_dir())/(info.id+".png");
       // Parity item 272: an empty cached PNG is not
       // registered as the icon (the Windows
       // installer's judgement); upsert keeps any
       // previous icon_path instead.
       if(lsm::runtime::app_icon_cache_usable(cached.string())){info.icon_path=cached.string();info.icon_source="guest";}
       {std::lock_guard<std::recursive_mutex> lk(mu);reg.load();reg.upsert(info);ok=reg.save();}
       if(!ok)err="could not save app registry";
     }else{
       {std::lock_guard<std::mutex> lk(install.mu);install.percent=35;install.stage="Installing";}
       {std::lock_guard<std::recursive_mutex> lk(mu);reg.load();ok=reg.register_app(path,info,err);}
     }
     if(ok){
       std::string icon=(fs::path(reg.icon_cache_dir())/(info.id+".png")).string();
       // Parity item 269: the install job still finishes
       // Done, but a failed icon conversion is logged by
       // name instead of discarded.
       if(!info.icon_path.empty()){
         bool converted=lsm::runtime::convert_icns_to_ico(info.icon_path,icon);
         std::string warning=lsm::runtime::app_icon_cache_warning(info.name,
           lsm::runtime::app_icon_cache_warm(true,converted,
             lsm::runtime::app_icon_cache_usable(icon)));
         if(!warning.empty())daemon_log(warning);
       }
       // No desktop shortcut on install/launch either: only the
       // Manager's per-app "Create desktop shortcut" creates one
       // (parity item 156, lsm/app_install_status.hpp).
     }
     std::lock_guard<std::mutex> lk(install.mu);
     if(install.job==job){install.running=false;install.done=true;install.ok=ok;install.percent=100;install.stage=ok?"Done":"Failed";install.error=err;if(ok)install.apps={info};}
   }).detach();
 }
 std::string builtin_id_for_path(const std::string& path){
   // Explicit table: scraping app.js matched the previous SYSTEM_APPS
   // entry (App Store was registered as com.apple.Dictionary).
   static const std::pair<const char*,const char*> kBuiltins[]={
     {"/Applications/Safari.app","com.apple.Safari"},
     {"/System/Applications/App Store.app","com.apple.AppStore"},
     {"/System/Library/CoreServices/Finder.app","com.apple.finder"},
   };
   for(auto&[p,id]:kBuiltins)if(path==p)return id;
   return {};
 }
 std::string install_status_json(){
   // Shared with Windows (lsm/app_install_status.hpp, parity
   // item 86); output is byte-identical to the historical
   // Linux JSON, vm_name included.
   std::lock_guard<std::mutex> lk(install.mu);
   lsm::runtime::AppInstallStatusFields s;
   s.job=install.job;s.running=install.running;s.done=install.done;
   s.ok=install.ok;s.opens=install.opens;s.percent=install.percent;
   s.stage=install.stage;s.file=install.file;s.error=install.error;
   s.vm_name=install.vm_name;
   for(auto&a:install.apps)s.apps.emplace_back(a.id,a.name);
   return lsm::runtime::app_install_status_json(s);
 }
 std::string pick_path(bool directory){
   // lsmd is often started outside the graphical session; without
   // DISPLAY/WAYLAND_DISPLAY zenity/kdialog exit instantly and the
   // button looks dead. Recover the standard per-user locations.
   recover_graphical_env();
   std::string out;
   if(has_cmd("zenity")){
     std::vector<std::string> a={"zenity","--file-selection",directory?"--directory":"--title=Choose a Mac app"};
     if(run_argv(a,&out)==0){while(!out.empty()&&(out.back()=='\n'||out.back()=='\r'))out.pop_back();return out;}
   }
   if(has_cmd("kdialog")){
     std::vector<std::string> a={"kdialog",directory?"--getexistingdirectory":"--getopenfilename",core_home()};
     if(run_argv(a,&out)==0){while(!out.empty()&&(out.back()=='\n'||out.back()=='\r'))out.pop_back();return out;}
   }
   return {};
 }
 static std::string core_home(){return lsm::core::linux_home_dir();}
 std::string diagnostics(){
   std::error_code ec;fs::create_directories(fs::path(root)/"logs",ec);
   auto now=std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
   fs::path out=fs::path(root)/"logs"/("diagnostics-"+std::to_string(now)+".txt");
   std::ofstream f(out);auto host=lsm::core::probe_host_system(root);auto st=vm.status(bridge.is_connected());
   f<<"LSM Linux diagnostics\nversion="<<lsm::kLsmVersion<<"\nroot="<<root<<"\nui_dir="<<ui_dir<<"\n"
    <<lsm::core::host_report_to_json(host)<<"\nvm_state="<<vm_state_name(st.state)<<"\nvm_pid="<<st.pid
    <<"\nqmp_reachable="<<st.qmp_reachable<<"\nguest_connected="<<bridge.is_connected()
    <<"\nprovision="<<provisioner.to_json()<<"\nqemu_cmdline="<<vm.build_qemu_command(cfg)
    <<"\nqemu_log_tail:\n"<<vm.read_qemu_log_tail(50)<<"\n";
   return out.string();
 }
 static bool valid_vm_name(const std::string& s){
   if(s.empty()||s.size()>63||s.front()=='-'||s.front()=='.'||s.find("..")!=std::string::npos)return false;
   for(unsigned char c:s)if(!(std::isalnum(c)||c=='-'||c=='_'||c=='.'))return false;
   return true;
 }
 fs::path vm_dir_for(const std::string& name)const{
   return fs::path(root)/"runtime"/"reims-ctl"/"vms"/name;
 }
 // Per-VM Mac Apps library. The legacy single library is migrated to
 // the VM that was current when per-VM libraries first ran, never
 // copied into other VMs.
 lsm::runtime::AppRegistry apps_for(const std::string& name){
   std::lock_guard<std::recursive_mutex> lk(mu);
   build_cfg();
   lsm::runtime::migrate_legacy_app_registry(root,cfg.name);
   return lsm::runtime::AppRegistry(lsm::runtime::app_registry_path(root,name));
 }
 bool vm_installed(const std::string& name)const{
   std::error_code ec;
   // Parity item 221: the shared disk judgement
   // (both disks; vm.toml alone is not installed).
   return lsm::runtime::vm_disks_installed(
       fs::exists(vm_dir_for(name)/"disk.qcow2",ec),
       fs::exists(vm_dir_for(name)/"opencore.qcow2",ec));
 }
 bool any_vm_installed()const{
   std::error_code ec;
   fs::path vms=fs::path(root)/"runtime"/"reims-ctl"/"vms";
   for(auto&e:fs::directory_iterator(vms,ec))
     if(e.is_directory(ec)&&fs::exists(e.path()/"disk.qcow2",ec))return true;
   return false;
 }
 bool bridge_for(const std::string& name)const{
   return lsm::runtime::guest_connected_for_vm(bridge_vm_name==name,bridge.is_connected(),false);
 }
 int vm_ssh_port(const std::string& name){
   long long port=0;
   if(parse_ll(toml_value(read_file(vm_dir_for(name)/"vm.toml"),"ssh_port"),port)&&
      port>0&&port<65536)return static_cast<int>(port);
   build_cfg();
   return name==cfg.name?cfg.ssh_forward_port:0;
 }
 bool guest_ssh_for(const std::string& name,std::string& target,std::string& key){
   // Strictly this VM's settings. An unscoped legacy guest-ssh.conf
   // is never inferred to belong to the selected/current VM: it was
   // a deleted GoldenGate's, and Tahoe Refresh apps logged in with
   // it (2026-12-13).
   lsm::runtime::GuestSshConfig cfg;
   if(!lsm::runtime::load_or_backfill_guest_ssh_config(root,name,cfg))return false;
   target=cfg.target;key=cfg.key;
   return true;
 }
 bool select_vm(const std::string& name,std::string& error){
   build_cfg();
   // Shared with Windows (parity item 180):
   // a rejection is the Linux 400, a missing
   // VM included.
   {bool valid=valid_vm_name(name);
    auto rejection=lsm::runtime::vm_select_rejection(valid,valid&&fs::is_directory(vm_dir_for(name)),name);
    if(rejection.code){error=rejection.error;return false;}}
   // Assign the legacy library to the outgoing current VM first.
   lsm::runtime::migrate_legacy_app_registry(root,cfg.name);
   if(name==cfg.name)return true;
   settings.current_vm=name;
   std::string saved=read_file(vm_dir_for(name)/"lsm-settings.conf");
   if(saved.find("display_mode=desktop")!=std::string::npos)settings.display_mode="desktop";
   else if(saved.find("display_mode=window")!=std::string::npos)settings.display_mode="window";
   // guest_performance is per-VM only: mirroring the selected VM's
   // mode into the global settings made the next VM inherit it
   // (Tahoe "performance" -> new GoldenGate reduceTransparency=1,
   // measured 2026-12-22).
   save_settings();build_cfg();
   update_env_file("LSM_VM_NAME",name);
   // Rootless windows belong to the bridge VM; never show them as
   // the newly selected VM's apps.
   // Hide (do not clear) the bridge VM's windows; switching back
   // shows them again without needing an agent resync.
   compositor.set_windows_visible(settings.display_mode=="window"&&bridge_vm_name==name);
   apply_dock_visibility_async(name,true);
   daemon_log("selected VM: "+name);
   return true;
 }
 // Shared with Windows (parity item 134);
 // the key=value reading is unchanged.
 std::map<std::string,std::string> parse_kv(const std::string& body)const{
   return lsm::runtime::daemon_parse_kv(body);
 }
 // Shared with Windows (parity item 144);
 // the integer reading is unchanged.
 static bool parse_ll(const std::string& s,long long& out){
   return lsm::runtime::daemon_parse_ll(s,out);
 }
 std::string vm_display_mode(const std::string& name,bool current,bool headless)const{
   if(current)return settings.display_mode;
   std::string saved=read_file(vm_dir_for(name)/"lsm-settings.conf");
   std::istringstream is(saved);std::string line;
   while(std::getline(is,line)){
     if(line.rfind("display_mode=",0)==0){
       std::string mode=line.substr(13);
       if(mode=="window"||mode=="desktop")return mode;
     }
   }
   return headless?"window":"desktop";
 }
 // Per-VM keys in lsm-settings.conf (display_mode, guest_performance).
 // Saving one key must preserve the others.
 std::string vm_setting(const std::string& name,const std::string& key)const{
   std::istringstream is(read_file(vm_dir_for(name)/"lsm-settings.conf"));
   std::string line,prefix=key+"=";
   while(std::getline(is,line))
     if(line.rfind(prefix,0)==0)return line.substr(prefix.size());
   return "";
 }
 bool save_vm_setting(const std::string& name,const std::string& key,
                      const std::string& value){
   std::error_code ec;fs::create_directories(vm_dir_for(name),ec);
   std::string kept,prefix=key+"=";
   std::istringstream is(read_file(vm_dir_for(name)/"lsm-settings.conf"));
   std::string line;
   while(std::getline(is,line))
     if(!line.empty()&&line.rfind(prefix,0)!=0)kept+=line+"\n";
   std::ofstream f(vm_dir_for(name)/"lsm-settings.conf",std::ios::trunc);
   if(!f)return false;
   f<<kept<<key<<"="<<value<<"\n";
   f.close();
   // Parity item 252: persisted means read back;
   // the stream state before close cannot see a
   // failed flush.
   return static_cast<bool>(f)&&vm_setting(name,key)==value;
 }
 bool save_vm_display_mode(const std::string& name,const std::string& mode){
   return save_vm_setting(name,"display_mode",mode);
 }
 // Guest performance is per VM: Tahoe rootless may want "performance"
 // (reduced transparency) while a Golden Gate desktop wants "off"
 // for full Liquid Glass/Metal effects. A VM that never set its own
 // mode defaults to "balanced" -- never the legacy global setting,
 // which mirrors whichever VM was selected last and leaked Tahoe's
 // "performance" (reduceTransparency) into a new GoldenGate whose
 // offline-setup had written full-glass defaults (2026-12-22).
 // GoldenGate fresh installs write guest_performance=off per-VM
 // (goldengate-install.sh), so "off" still wins there.
 std::string vm_guest_performance(const std::string& name)const{
   std::string v=vm_setting(name,"guest_performance");
   if(v=="off"||v=="balanced"||v=="performance")return v;
   return "balanced";
 }
 // Seamless Desktop/Window switching: the VM always starts with
 // its desktop window (never headless outside fresh install), and
 // mode switches only hide/show host windows. Desktop mode
 // materialises the "Linux Subsystem for macOS" window
 // (unminimize, restore taskbar/pager/switcher presence) and hides
 // rootless windows; Window mode hides the desktop window
 // completely (minimized plus skip-taskbar/pager/switcher) and
 // shows rootless windows. No VM restart, so guest windows,
 // focus, input and clipboard are preserved.
 //
 // Focus rule (user instruction 2026-12-10): nothing here may
 // steal focus. Showing a window never activates it; only an
 // explicit macOS Desktop press (activate=true, from
 // /api/desktop/open or a VM "desktop" action) brings it to the
 // front. Periodic work only re-hides the window in Window mode
 // and never unminimizes or activates in Desktop mode, so a
 // window the user minimized stays minimized.
 //
 // The window is matched by QEMU pid first: two VMs can run at
 // once (Tahoe and GoldenGate) and their windows used to share
 // one caption, so a caption match showed/hid/activated both.
 // The caption (with the VM name, lsm-window-focus-resolution.patch) is the
 // fallback where no pid file is readable.
 long long vm_qemu_pid(const std::string& name){
   std::string text=read_file(vm_dir_for(name)/"qemu.pid");
   long long pid=0;
   if(parse_ll(text.substr(0,text.find_first_of("\r\n")),pid)&&pid>0&&
      ::kill(static_cast<pid_t>(pid),0)==0)return pid;
   return 0;
 }
 bool desktop_window_set_visible(bool visible,bool activate=false,
                                 const std::string& vm_name=""){
   std::lock_guard<std::mutex> desktop_lk(desktop_window_mu);
   std::string name=vm_name.empty()?cfg.name:vm_name;
   long long pid=vm_qemu_pid(name);
   // KWin (Wayland) via a one-shot script; X11 tools as fallback.
   const char* qdbus=has_cmd("qdbus6")?"qdbus6":(has_cmd("qdbus")?"qdbus":nullptr);
   if(qdbus){
     std::error_code ec;
     fs::path dir=fs::path(root)/"runtime"/"config";
     fs::create_directories(dir,ec);
     fs::path script=dir/"lsm-kwin-desktop.js";
     {std::ofstream f(script,std::ios::trunc);
      f<<"const lsmPid = "<<pid<<";\n"
       <<"const lsmName = '"<<name<<"';\n"
       <<"for (const w of workspace.windowList()) {\n"
       <<"  const lsmCaption = w.caption.startsWith('Linux Subsystem for macOS')"
         " || w.caption.startsWith('Reims vGPU');\n"
       <<"  const lsmMatch = lsmPid > 0 ? (w.pid === lsmPid && lsmCaption)\n"
       <<"    : (lsmCaption && w.caption.includes(lsmName));\n"
       <<"  if (lsmMatch) {\n"
       <<"    w.skipTaskbar = "<<(visible?"false":"true")<<";\n"
       <<"    w.skipPager = "<<(visible?"false":"true")<<";\n"
       <<"    w.skipSwitcher = "<<(visible?"false":"true")<<";\n";
      // Showing without an explicit Desktop press must not raise
      // or unminimize over the user's work: only restore the
      // taskbar presence above. Hiding always minimizes.
      if(!visible||activate)
        f<<"    w.minimized = "<<(visible?"false":"true")<<";\n";
      if(visible&&activate)f<<"    workspace.activeWindow = w;\n";
      f<<"  }\n}\n";}
     if(!std::getenv("DBUS_SESSION_BUS_ADDRESS")){
       std::string bus="unix:path=/run/user/"+
         std::to_string(static_cast<long long>(::getuid()))+"/bus";
       ::setenv("DBUS_SESSION_BUS_ADDRESS",bus.c_str(),0);
     }
     std::string script_name="lsm-desktop-"+std::to_string(
       static_cast<long long>(::getpid()))+"-"+
       std::to_string(++desktop_window_script_seq);
     std::string out;
     if(run_argv({qdbus,"org.kde.KWin","/Scripting",
                  "org.kde.kwin.Scripting.loadScript",
                  script.string(),script_name},&out)!=0)return false;
     while(!out.empty()&&(out.back()=='\n'||out.back()=='\r'||out.back()==' '))
       out.pop_back();
     bool ok=run_argv({qdbus,"org.kde.KWin","/Scripting/Script"+out,
                       "org.kde.kwin.Script.run"})==0;
     run_argv({qdbus,"org.kde.KWin","/Scripting",
               "org.kde.kwin.Scripting.unloadScript",script_name});
     if(ok)return true;
   }
   // X11 fallback, matched by the VM's caption where the runtime
   // titles it so; the old shared title stays for an unpatched
   // runtime. Map/unmap only: activation is the explicit press.
   std::string title_re="^Linux Subsystem for macOS.*"+name;
   if(has_cmd("xdotool")){
     if(!visible)
       return run_argv({"xdotool","search","--name",title_re,
                        "windowunmap"})==0;
     if(run_argv({"xdotool","search","--name",title_re,
                  "windowmap"})!=0)return false;
     if(!activate)return true;
     return run_argv({"xdotool","search","--name",title_re,
                      "windowactivate"})==0;
   }
   if(has_cmd("kdotool")){
     if(!visible)
       return run_argv({"kdotool","search","--name",title_re,
                        "windowminimize"})==0;
     if(!activate)return true; // already mapped; do not raise
     return run_argv({"kdotool","search","--name",title_re,
                      "windowactivate"})==0;
   }
   if(has_cmd("wmctrl")){
     std::string title="Linux Subsystem for macOS - "+name;
     if(visible){
       if(!activate)
         return run_argv({"wmctrl","-r",title,"-b",
                          "remove,skip_taskbar,skip_pager,hidden"})==0;
       return run_argv({"wmctrl","-a",title})==0;
     }
     return run_argv({"wmctrl","-r",title,"-b",
                      "add,skip_taskbar,skip_pager,hidden"})==0;
   }
   return false;
 }
 // Window mode: hide the runtime window as soon as it maps, not
 // only after the guest agent connects. A launch used to leave
 // the QEMU desktop in front for over a minute: launch/start did
 // not hide it at all, and the periodic re-hide was gated on the
 // guest bridge and ran only every 30 s (measured 2026-12-12,
 // Tahoe started 19:25:32, first hide 19:26:44). Retry briefly
 // because the pid file and the KWin window can appear after the
 // start call returns; abort if the user switches to Desktop.
 void hide_desktop_window_soon(const std::string& vm_name=""){
   std::string name=vm_name.empty()?cfg.name:vm_name;
   std::thread([this,name]{
     for(int i=0;i<40&&!g_stop;++i){
       bool window_mode;
       {std::lock_guard<std::recursive_mutex> state_lk(state_mu);
        window_mode=name==cfg.name
         ? settings.display_mode=="window"
         : vm_display_mode(name,false,false)=="window";}
       if(!window_mode)return;
       desktop_window_set_visible(false,false,name);
       std::this_thread::sleep_for(
         std::chrono::milliseconds(i<10?250:1000));
     }
   }).detach();
 }
 // Explicit macOS Desktop press: bring the window forward, and
 // again after the no-focus-steal window (3 s) in case the first
 // activation was handed back as an appearance steal.
 void activate_desktop_explicit(const std::string& vm_name=""){
   desktop_window_set_visible(true,true,vm_name);
   std::string name=vm_name;
   std::thread([this,name]{
     std::this_thread::sleep_for(std::chrono::seconds(4));
     desktop_window_set_visible(true,true,name);
   }).detach();
 }
 bool set_display_mode(const std::string& mode,bool activate=false){
   // Global settings and the per-VM file must never disagree.
   build_cfg();
   settings.display_mode=mode;
   bool persisted=save_settings();
   persisted=save_vm_display_mode(cfg.name,mode)&&persisted;
   // Applies to rootless visibility immediately, even while the VM
   // keeps running: Desktop mode hides every rootless window and
   // blocks new ones; Window mode re-shows the tracked windows.
   // (The QEMU display itself still switches at next start /
   // desktop-open, as before.) A settings change alone never
   // activates the desktop window (focus rule above).
   if(mode=="desktop"){
     compositor.set_windows_visible(false);
     desktop_window_set_visible(true,activate);
   }else{
     desktop_window_set_visible(false);
     hide_desktop_window_soon();
     ensure_compositor();
   }
   send_rootless_visible();
   apply_dock_visibility_async(cfg.name,true);
   return persisted;
 }
 bool wait_vm_stopped(const std::string& name,int seconds=100){
   for(int i=0;i<seconds;++i){
     if(!show_running(vm_show(name)))return true;
     std::this_thread::sleep_for(std::chrono::seconds(1));
   }
   return !show_running(vm_show(name));
 }
 std::string vm_show(const std::string& name,int* rc_out=nullptr){
   std::string out;int rc=provisioner.reims("show "+name,&out);if(rc_out)*rc_out=rc;return out;
 }
 static bool show_running(const std::string& show){
   return show.find("state         running")!=std::string::npos||show.find("state running")!=std::string::npos;
 }
 // ---- Shared folders (per VM, WebDAV at ~/Linux in the guest) ----
 std::string webdav_token_for(const std::string& name){
   fs::path p=config_dir()/("webdav-token-"+name+".txt");
   std::string t=read_file(p);
   while(!t.empty()&&(t.back()=='\n'||t.back()=='\r'||t.back()==' '))t.pop_back();
   if(t.size()>=16){tighten_token(p,"shared folders of "+name);return t;}
   std::random_device rd;std::ostringstream o;
   for(int i=0;i<4;++i)o<<std::hex<<rd();
   t=o.str();std::error_code ec;fs::create_directories(config_dir(),ec);
   {std::ofstream f(p,std::ios::trunc);f<<t<<"\n";f.close();}
   tighten_token(p,"shared folders of "+name);
   // Parity item 255: as webdav_token() above; the label
   // names the VM, never the token.
   std::string saved=read_file(p);
   while(!saved.empty()&&(saved.back()=='\n'||saved.back()=='\r'||saved.back()==' '))saved.pop_back();
   std::string log=lsm::runtime::share_token_persist_log(
     "shared folders of "+name,
     lsm::runtime::internal_save_readback_matches(t,saved));
   if(!log.empty())daemon_log(log);
   return t;
 }
 void refresh_webdav_shares(const std::string& name){
   if(!webdav)return;
   std::vector<lsm::runtime::WebDavServer::Share> shares;
   const char* home=std::getenv("HOME");
   shares.push_back({"home",home&&*home?home:"/tmp",false});
   for(auto&f:lsm::runtime::load_shared_folders(root,name))
     shares.push_back({f.name,f.host_path,f.read_only});
   webdav->set_shares(webdav_token_for(name),shares);
 }
 std::string shared_folders_json(const std::string& name){
   // Shared with the Windows daemon; byte-identical JSON (asserted
   // in tests/lsm_shared_folders_tests.cpp).
   auto folders=lsm::runtime::load_shared_folders(root,name);
   bool running=show_running(vm_show(name));
   std::string hash=lsm::runtime::shared_folders_serialize(folders);
   bool applied=shared_applied[name]==hash&&running;
   return lsm::runtime::shared_folders_status_json(name,folders,running,applied);
 }
 // Mounts/refreshes ~/Linux in the guest over SSH and installs the
 // login LaunchAgent. Async: SSH/mount must not block the Manager
 // API or the daemon tick. Retried from the tick until it succeeds
 // (guest still booting, SSH not up yet, ...).
 void apply_shared_folders_async(const std::string& name,bool force){
   refresh_webdav_shares(name);
   auto folders=lsm::runtime::load_shared_folders(root,name);
   std::string hash=lsm::runtime::shared_folders_serialize(folders);
   if(!force&&shared_applied[name]==hash)return;
   if(shared_applying.count(name))return;
   auto now=std::chrono::steady_clock::now();
   if(!force&&shared_retry_after[name]>now)return;
   if(!show_running(vm_show(name)))return;
   int port=vm_ssh_port(name);
   std::string target,key;
   if(port<=0||!guest_ssh_for(name,target,key)){
     shared_retry_after[name]=now+std::chrono::seconds(30);
     return;
   }
   std::string url=webdav?webdav->guest_url_for(webdav_token_for(name)):"";
   std::string script=lsm::runtime::shared_folder_guest_script(url);
   if(script.empty())return;
   std::vector<std::string> argv;
   if(has_cmd("timeout")){argv.push_back("timeout");argv.push_back("25");}
   argv.insert(argv.end(),{"ssh","-o","BatchMode=yes","-o","ConnectTimeout=5",
     "-p",std::to_string(port)});
   if(!key.empty()){argv.push_back("-i");argv.push_back(key);
     argv.push_back("-o");argv.push_back("IdentitiesOnly=yes");}
   argv.insert(argv.end(),{"-o","StrictHostKeyChecking=no","-o",
     "UserKnownHostsFile=/dev/null","-o","LogLevel=ERROR",target,script});
   shared_applying.insert(name);
   std::thread([this,name,hash,argv]{
     std::string out;int rc=run_argv(argv,&out);
     std::lock_guard<std::recursive_mutex> lk(state_mu);
     shared_applying.erase(name);
     if(rc==0){
       shared_applied[name]=hash;
       shared_failures[name]=0;
       daemon_log("shared folders mounted in "+name+" at ~/Linux");
     }else{
       // Exponential backoff (30 s -> 300 s cap) and log only the
       // first failure plus every 10th: a guest where mount_webdav
       // keeps failing (measured 2026-12-22 GoldenGate: rc=22,
       // 1570 identical log lines) otherwise gets an SSH+mount
       // attempt every 30 s forever, hitching the guest each time.
       int fails=++shared_failures[name];
       int delay=std::min(300,30<<std::min(4,fails-1));
       shared_retry_after[name]=
         std::chrono::steady_clock::now()+std::chrono::seconds(delay);
       if(fails==1||fails%10==0)
         daemon_log("shared folders mount failed for "+name+
                    " (attempt "+std::to_string(fails)+", retry in "+
                    std::to_string(delay)+"s): "+out);
     }
   }).detach();
 }
 // Dock visibility follows the display mode (shared with Windows,
 // lsm/dock_visibility.hpp): visible on the desktop, autohide with
 // a day-long delay in WindowMode so it stays out of rootless
 // crops. The trim re-hides it on every streamer/agent connect and
 // nothing undid that on Linux either, so a desktop could come up
 // with no Dock; the guest marker (~/.lsm-dock-mode) makes the
 // trim respect the mode. Applied over guest SSH like shared
 // folders: on every display-mode change, and forced from the tick
 // when the guest (re)appears; the guest script dedups via marker
 // + live autohide, so an unchanged mode restarts nothing.
 void apply_dock_visibility_async(const std::string& name,bool force){
   build_cfg();
   std::string mode=name==cfg.name?settings.display_mode
                                  :vm_display_mode(name,false,false);
   std::string script=lsm::runtime::dock_visibility_guest_script(mode);
   if(script.empty())return;
   if(!force&&dock_applied[name]==mode)return;
   if(dock_applying.count(name))return;
   auto now=std::chrono::steady_clock::now();
   if(!force&&dock_retry_after[name]>now)return;
   if(provisioner.busy())return; // install drives the guest itself
   if(!show_running(vm_show(name)))return;
   int port=vm_ssh_port(name);
   std::string target,key;
   if(port<=0||!guest_ssh_for(name,target,key)){
     dock_retry_after[name]=now+std::chrono::seconds(30);
     return;
   }
   std::vector<std::string> argv;
   if(has_cmd("timeout")){argv.push_back("timeout");argv.push_back("25");}
   argv.insert(argv.end(),{"ssh","-o","BatchMode=yes","-o","ConnectTimeout=5",
     "-p",std::to_string(port)});
   if(!key.empty()){argv.push_back("-i");argv.push_back(key);
     argv.push_back("-o");argv.push_back("IdentitiesOnly=yes");}
   argv.insert(argv.end(),{"-o","StrictHostKeyChecking=no","-o",
     "UserKnownHostsFile=/dev/null","-o","LogLevel=ERROR",target,script});
   dock_applying.insert(name);
   std::thread([this,name,mode,argv]{
     std::string out;int rc=run_argv(argv,&out);
     std::lock_guard<std::recursive_mutex> lk(state_mu);
     dock_applying.erase(name);
     if(rc==0){
       dock_applied[name]=mode;
       dock_failures[name]=0;
       daemon_log("dock visibility "+mode+" applied in "+name);
     }else{
       int fails=++dock_failures[name];
       int delay=std::min(300,30<<std::min(4,fails-1));
       dock_retry_after[name]=
         std::chrono::steady_clock::now()+std::chrono::seconds(delay);
       if(fails==1||fails%10==0)
         daemon_log("dock visibility apply failed for "+name+
                    " (attempt "+std::to_string(fails)+", retry in "+
                    std::to_string(delay)+"s): "+out);
     }
   }).detach();
 }
 void dock_visibility_tick(){
   build_cfg();
   // Only the current VM is auto-applied, like shared folders.
   // Force when the bridge guest is connected so a guest re-hidden
   // by the trim (or a fresh install finishing in desktop mode)
   // self-heals; the guest script dedups an unchanged mode.
   apply_dock_visibility_async(cfg.name,bridge_for(cfg.name));
 }
 void shared_folders_tick(){
   build_cfg();
   // Only the current VM is auto-applied; other running VMs keep
   // their login LaunchAgent mount, and their token mappings stay
   // registered in the WebDAV server.
   apply_shared_folders_async(cfg.name,false);
 }
 static std::string toml_value(const std::string& text,const std::string& key){
   std::istringstream is(text);std::string line;
   while(std::getline(is,line)){
     auto eq=line.find('=');if(eq==std::string::npos)continue;
     std::string k=line.substr(0,eq);
     while(!k.empty()&&(k.back()==' '||k.back()=='\t'))k.pop_back();
     if(k!=key)continue;
     std::string v=line.substr(eq+1);
     size_t b=v.find_first_not_of(" \t\"");size_t e=v.find_last_not_of(" \t\"\r");
     return b==std::string::npos?"":v.substr(b,e-b+1);
   }
   return {};
 }

 static std::string csr_hex(uint32_t v){
   char buf[16];snprintf(buf,sizeof buf,"0x%X",v);return buf;
 }
 static std::string csr_profile_for(uint32_t v){
   if(v==0)return "sip";if(v==0x2)return "minimal";if(v==0xFFF)return "oclp";
   return "custom";
 }
 // Current SIP/OpenCore csr state of one VM for VM Settings. Reading the
 // OpenCore image is safe while the VM runs (same as the SMBIOS read).
 std::string sip_status_json(const std::string& name,bool running){
   fs::path oc=vm_dir_for(name)/"opencore.qcow2";
   uint32_t csr=0;bool present=false;std::string boot_args,err;
   bool ok=lsm::runtime::opencore_read_csr_qcow2(oc.string(),csr,present,err);
   bool boot_present=false;
   if(ok)ok=lsm::runtime::opencore_read_boot_args_qcow2(
       oc.string(),boot_args,boot_present,err);
   lsm::runtime::TemporaryCsrState st;
   bool have_state=lsm::runtime::load_temporary_csr_state(root,name,st);
   std::string backup=have_state?st.backup_path:"";
   if(backup.empty()||!fs::exists(backup)){
     // Fall back to the newest whole-image backup beside opencore.qcow2.
     std::error_code ec;std::string newest;fs::file_time_type newest_time{};
     for(auto& e:fs::directory_iterator(vm_dir_for(name),ec)){
       std::string fn=e.path().filename().string();
       if(fn.rfind("opencore.qcow2.bak",0)!=0)continue;
       auto t=e.last_write_time(ec);if(ec)continue;
       if(newest.empty()||t>newest_time){newest=e.path().string();newest_time=t;}
     }
     backup=newest;
   }
   lsm::runtime::CsrOptions cur;
   cur.profile=csr_profile_for(csr);cur.value=csr;
   cur.temporary=have_state?st.temporary:true;
   cur.boot_args=boot_args;cur.boot_args_set=true;
   lsm::runtime::VmSipStatusAnswer a;
   a.ok=ok;a.error=ok?"":err;a.csr_value=csr;
   a.csr_value_hex=csr_hex(csr);a.csr_present=present;
   a.profile=csr_profile_for(csr);a.boot_args=boot_args;
   a.running=running;
   a.temporary_active=have_state&&st.temporary&&!st.pending_apply;
   a.pending_apply=have_state&&st.pending_apply;
   a.pending_restore=have_state&&st.pending_restore;
   a.pending_csr_hex=have_state&&st.pending_apply?csr_hex(st.pending_csr):"";
   a.original_csr_hex=have_state?csr_hex(st.original_csr):"";
   a.original_boot_args=have_state?st.original_boot_args:"";
   a.backup_path=backup;
   a.can_restore=have_state||!backup.empty();
   a.options_json=lsm::runtime::csr_options_json(cur);
   return lsm::runtime::vm_sip_status_json(a);
 }
 // Perform a queued SIP apply/restore before the VM starts. No-op when
 // nothing is queued or the VM is already running.
 bool apply_pending_sip(const std::string& name,std::string& error){
   if(show_running(vm_show(name)))return true;
   bool applied=false;
   return lsm::runtime::apply_pending_csr(root,name,error,applied);
 }
 std::string vm_settings_json(const std::string& name,int& code){
   if(!valid_vm_name(name)){code=400;return err_json("invalid VM name");}
   fs::path dir=vm_dir_for(name);
   if(!fs::is_directory(dir)){code=404;return err_json("VM not found: "+name);}
   build_cfg();
   bool current=name==cfg.name;
   std::string show=vm_show(name);
   bool running=show_running(show);
   bool headless=running&&show.find("running headless")!=std::string::npos;
   std::string toml=read_file(dir/"vm.toml");
   auto toml_int=[&](const std::string& k,long long fallback){
     try{std::string v=toml_value(toml,k);return v.empty()?fallback:std::stoll(v);}catch(...){return fallback;}
   };
   long long cpus=toml_int("cpus",settings.cpus);
   long long memory=toml_int("memory_mib",settings.ram_mb);
   std::string display=vm_display_mode(name,current,headless);
   lsm::runtime::DiskImageInfo disk;std::string disk_err;
   bool disk_ok=lsm::runtime::disk_inspect((dir/"disk.qcow2").string(),disk,disk_err);
   std::string smbios="null";lsm::runtime::SmbiosIdentity id;std::string smbios_err;
   if(lsm::runtime::smbios_read_opencore_qcow2((dir/"opencore.qcow2").string(),id,smbios_err))
     smbios=lsm::runtime::smbios_to_json(id);
   fs::path iso=fs::path(root)/"agent"/"lsm-guest-agent.iso";
   std::string installer=toml_value(toml,"installer");
   bool iso_mounted=!installer.empty()&&fs::path(installer).filename()=="lsm-guest-agent.iso";
   std::string origin="unknown",phase="";
   if(current){
     lsm::runtime::FreshInstallState st;
     if(lsm::runtime::load_fresh_install_state(root,st)){origin=st.origin;phase=st.phase;}
   }
   std::vector<std::string> imported_files;std::error_code ec;
   for(auto& e:fs::directory_iterator(dir/"imported",ec))
     imported_files.push_back(e.path().filename().string());
   int perm=current?bridge.screen_recording():-1;
   lsm::runtime::VmDeleteInfo del_info;std::string del_err;
   bool del_ok=lsm::runtime::vm_delete_inspect(root,name,del_info,del_err);
   // Parity item 117: the settings answer is built by the shared
   // header (Linux bytes verbatim); scales keep the ostream
   // formatting this daemon always used.
   auto fmt_scale=[](double v){std::ostringstream o;o<<v;return o.str();};
   lsm::runtime::VmSettingsAnswer a;
   a.name=name;a.current=current;
   a.state=lsm::runtime::vm_run_state(running,headless);
   a.running=running;a.headless=headless;
   a.display_mode=display;
   a.rootless_backend=settings.rootless_backend;
   a.rootless_backend_active=compositor.active_backend();
   a.rootless_backend_note=compositor.backend_note();
   a.rootless_scale=settings.rootless_scale;
   a.guest_performance=vm_guest_performance(name);
   a.cpu_pinning=settings.cpu_pinning;
   a.guest_resolution=toml_value(toml,"resolution");
   a.guest_resolution_auto=toml_value(toml,"LSM_AUTO_RESOLUTION")!="0";
   a.guest_refresh_rate=toml_value(toml,"refresh_rate");
   a.host_scale=fmt_scale(compositor.host_scale());
   a.effective_scale=fmt_scale(compositor.effective_scale());
   a.guest_density=fmt_scale(compositor.guest_density());
   a.monitors_json=monitors_json();
   a.cpus=cpus;a.memory_mib=memory;
   a.disk_path=(dir/"disk.qcow2").string();
   a.disk_ok=disk_ok;
   a.disk_virtual_bytes=disk.virtual_bytes;
   a.disk_file_bytes=disk.file_bytes;
   a.disk_format=disk.format;
   a.smbios_json=smbios;
   a.sip_json=sip_status_json(name,running);
   a.agent_iso_path=iso.string();
   a.agent_iso_built=fs::exists(iso);
   a.agent_iso_mounted=iso_mounted;
   a.install_routes={"offline repair: Repair guest integration in Manager (Recovery, no macOS password)","ssh: lsm guest-agent install (Remote Login)","iso: double-click install.command on the LSM_AGENT volume"};
   a.guest_agent_connected=current&&bridge.is_connected();
   a.screen_recording=perm==1?"granted":perm==0?"denied":"unknown";
   a.session_status=current&&bridge.is_connected()?"logged-in session connected":"unknown";
   a.import_origin=origin;a.import_phase=phase;
   a.import_files=imported_files;
   a.delete_ok=del_ok;a.delete_bytes=del_info.total_bytes;
   a.delete_running=del_info.running;
   a.delete_warnings=del_info.warnings;
   a.delete_error=del_err;
   a.applies_display_mode="next-start-or-desktop-open";
   a.applies_rootless_backend="immediately";
   a.applies_rootless_scale="immediately";
   a.applies_guest_performance="immediately";
   a.applies_cpu_pinning="immediately";
   return lsm::runtime::vm_settings_json(a);
 }

 std::vector<std::string> vm_names(){
   // Shared with Windows (parity item 204): a VM folder may live
   // on a large secondary mount, linked back here (Golden Gate
   // capacity placement); a linked folder counts only with its
   // vm.toml. The listing rule is unchanged.
   return lsm::runtime::vm_folder_names(
       fs::path(root)/"runtime"/"reims-ctl"/"vms",
       [](const std::string& name){return valid_vm_name(name);});
 }
 std::string delete_vm(const std::string& name,const std::string& confirm_name,
                       bool stop_if_running,int& code){
   build_cfg();
   if(!valid_vm_name(name)){code=400;return err_json("invalid VM name");}
   if(confirm_name!=name){
     code=400;
     return err_json("Deletion was not confirmed: type the VM name exactly ('"+name+"') to delete it.");
   }
   {std::lock_guard<std::mutex> lk(import_job.mu);
    if(import_job.running&&import_job.vm_name==name){
      code=409;return err_json("VM '"+name+"' is being imported; wait for the import to finish before deleting it.");
    }}
   if(provisioner.busy()){
     code=409;return err_json("Setup is in progress; wait for it to finish before deleting a VM.");
   }
   lsm::runtime::VmDeleteInfo info;std::string err;
   if(!lsm::runtime::vm_delete_inspect(root,name,info,err)){
     code=err.rfind("VM not found",0)==0?404:409;
     return err_json(err);
   }
   bool was_current=name==cfg.name;
   bool running=info.running||show_running(vm_show(name));
   if(running&&!stop_if_running){
     code=409;
     return lsm::runtime::vm_delete_needs_stop_json(name);
   }
   if(running){
     bool stopped=false;
     if(was_current)stopped=stop_current_vm(100);
     else{
       // Shared with Windows (parity item 198); the
       // waits, condition and bytes are unchanged.
       std::string out;
       int rc=provisioner.reims("stop "+name,&out);
       stopped=lsm::runtime::vm_delete_waits_for_graceful_stop(rc)&&wait_vm_stopped(name,lsm::runtime::kVmDeleteStopWaitSeconds);
       if(lsm::runtime::vm_delete_force_stop_needed(stopped)){
         provisioner.reims("stop "+name+" --force",&out);
         stopped=wait_vm_stopped(name,lsm::runtime::kVmDeleteForceStopWaitSeconds);
       }
       if(!stopped&&rc!=0){
         code=409;
         return err_json(lsm::runtime::vm_delete_stop_failure_error(name,rc,failure_detail(out,rc,"LSM runtime stop")));
       }
     }
     if(!stopped){
       code=409;
       return err_json(lsm::runtime::vm_delete_stop_failure_error(name,0,""));
     }
   }
   if(!lsm::runtime::vm_delete(root,name,confirm_name,info,err)){
     code=409;return err_json(err);
   }
   std::vector<std::string> remaining=vm_names();
   std::string current=cfg.name;
   // Parity item 257: the delete cleanup discarded
   // every removal, so a record that stayed (the
   // app library, guest SSH config, shared-folder
   // config, WebDAV token, legacy app library,
   // fresh-install state) was inherited by a VM
   // recreated under the same name behind the
   // deleted answer with no trace. Verify each
   // record is gone and log the shared line
   // naming the leftovers; the answer is
   // unchanged because the VM is already deleted.
   std::vector<std::string> delete_leftovers;
   auto delete_gone=[&](const char* label,const fs::path& path){
     std::error_code xec;
     if(fs::exists(path,xec)||xec)delete_leftovers.push_back(label);};
   {
     // The deleted VM's app library, icons and shortcuts go with it;
     // other VMs' libraries are untouched.
     std::error_code ec;
     auto reg=apps_for(name);reg.load();
     for(auto& app:reg.list())
       lsm::runtime::remove_app_shortcuts(app.name,app.id,name);
     fs::remove(lsm::runtime::app_registry_path(root,name),ec);
     delete_gone("app registry",lsm::runtime::app_registry_path(root,name));
     fs::remove_all(config_dir()/"apps"/name,ec);
     delete_gone("app registry folder",config_dir()/"apps"/name);
     lsm::runtime::remove_guest_ssh_config(root,name);
     {lsm::runtime::GuestSshConfig ssh;
      if(lsm::runtime::load_guest_ssh_config(root,name,ssh))
        delete_leftovers.push_back("guest SSH config");}
     if(webdav)webdav->clear_shares(webdav_token_for(name));
     fs::remove(lsm::runtime::shared_folders_config_path(root,name),ec);
     delete_gone("shared-folder config",lsm::runtime::shared_folders_config_path(root,name));
     fs::remove(config_dir()/("webdav-token-"+name+".txt"),ec);
     delete_gone("WebDAV token",config_dir()/("webdav-token-"+name+".txt"));
     shared_applied.erase(name);shared_retry_after.erase(name);
     if(lsm::runtime::legacy_app_registry_owner(root)==name){
       fs::remove(config_dir()/"apps.json",ec);
       delete_gone("legacy app library",config_dir()/"apps.json");
       fs::remove(config_dir()/"apps"/".legacy-owner",ec);
       delete_gone("legacy app-library owner",config_dir()/"apps"/".legacy-owner");
     }
     if(bridge_vm_name==name)bridge_vm_name.clear();
   }
   if(was_current){
     compositor.clear_windows();
     current=remaining.empty()?"":remaining.front();
     settings.current_vm=current;
     if(!current.empty())
       settings.display_mode=vm_display_mode(current,false,false);
     save_settings();
     if(settings.display_mode!="window")compositor.set_windows_visible(false);
     update_env_file("LSM_VM_NAME",current);
     std::error_code ec;
     fs::remove(config_dir()/"fresh-install.state",ec);
     delete_gone("fresh-install state",config_dir()/"fresh-install.state");
     if(remaining.empty()){
       // No VM remains: generated Mac-app shortcuts would point at a
       // deleted guest, so clear them. The Manager shortcut is kept.
       lsm::runtime::remove_generated_app_shortcuts();
       fs::remove(fs::path(root)/"runtime"/"config"/"apps.json",ec);
       delete_gone("legacy app library",fs::path(root)/"runtime"/"config"/"apps.json");
     }
     build_cfg();
     current=cfg.name;
     if(remaining.empty())current="";
   }
   {std::string log=lsm::runtime::vm_delete_cleanup_leftover_log(
      name,delete_leftovers);
    if(!log.empty())daemon_log(log);}
   return lsm::runtime::vm_delete_deleted_json(
       name,info.total_bytes,was_current,current,nullptr,
       remaining,info.warnings);
 }
 void update_env_file(const std::string& key,const std::string& value){
   const char* env_file=std::getenv("LSM_ENV_FILE");
   if(!env_file||!*env_file)return;
   std::string text=read_file(env_file);std::istringstream is(text);std::string line,out;bool done=false;
   while(std::getline(is,line)){
     if(line.rfind("export "+key+"=",0)==0){out+="export "+key+"="+value+"\n";done=true;}
     else out+=line+"\n";
   }
   if(!done)out+="export "+key+"="+value+"\n";
   // Parity item 254: verify the rewrite
   // landed (close, then read back raw)
   // and log a failure naming the key,
   // instead of discarding the stream
   // result and leaving the wrapper to
   // source the previous value. The env
   // file is a secondary record, so the
   // callers' answers are unchanged.
   bool persisted=false;
   {std::ofstream f(env_file,std::ios::trunc);
    if(f){f<<out;f.close();persisted=static_cast<bool>(f);}}
   if(persisted)persisted=read_file(env_file)==out;
   std::string log=lsm::runtime::env_file_persist_log(key,persisted);
   if(!log.empty())daemon_log(log);
 }
 bool switch_storage(const std::string& selected,std::string& new_root,
                     lsm::runtime::StorageInfo& info,std::string& error){
   // Shared with Windows (parity item 153);
   // the gate order and wording are unchanged,
   // and the path/picker still come first.
   bool setup_busy=provisioner.busy();
   bool import_running=false;
   {std::lock_guard<std::mutex> lk(import_job.mu);
    import_running=import_job.running;}
   bool macos_running=false;
   if(!setup_busy&&!import_running){
     build_cfg();
     macos_running=show_running(vm_show(cfg.name));
   }
   const auto gate=lsm::runtime::setup_storage_gate(
       setup_busy,import_running,macos_running);
   if(!gate.proceed){error=gate.error;return false;}
   std::string old_root=root;
   if(!lsm::runtime::prepare_storage_root(selected,old_root,new_root,info,error))return false;
   if(new_root!=old_root){
     // Parity item 254: save the root
     // record before switching the session,
     // and refuse the change when it does
     // not persist, instead of answering
     // the changed storage for a switch the
     // next daemon start silently reversed
     // to the previous root.
     if(!lsm::core::save_lsm_root(new_root)){
       error=lsm::runtime::kSetupStorageRootPersistError;
       return false;
     }
     Settings keep=settings;
     root=new_root;
     provisioner.set_root(root);
     load_settings();
     // A fresh storage root has no settings yet: carry the current
     // choices over instead of silently resetting them.
     if(!fs::exists(config_dir()/"linux-settings.txt"))settings=keep;
     save_settings();
     build_cfg();
     lsm::runtime::migrate_legacy_app_registry(root,cfg.name);
     update_env_file("LSM_ROOT",root);
     std::error_code ec;fs::create_directories(fs::path(old_root)/"runtime"/"config",ec);
     // Parity item 254: the marker in the
     // previous root is a secondary record;
     // verify it and log a failure instead
     // of discarding the stream result.
     bool marker_persisted=false;
     {std::ofstream marker(fs::path(old_root)/"runtime"/"config"/"storage-location.txt",std::ios::trunc);
      if(marker){marker<<root<<"\n";marker.close();
       marker_persisted=static_cast<bool>(marker);}}
     if(marker_persisted)
       marker_persisted=read_file(fs::path(old_root)/"runtime"/"config"/"storage-location.txt")==root+"\n";
     std::string log=lsm::runtime::storage_marker_persist_log(marker_persisted);
     if(!log.empty())daemon_log(log);
   }
   return true;
 }

 // Install-job persistence: the latest job (Golden Gate / import)
 // survives an lsmd restart. A job that was running when lsmd died
 // is reported failed+interrupted (never left "installing"), and a
 // failed/ready job is kept until the next job starts.
 fs::path import_job_state_path()const{
   return config_dir()/"install-job.state";}
 void persist_import_job(){
   std::lock_guard<std::mutex> lk(import_job.mu);
   if(!import_job.active)return;
   auto one=[](std::string v){for(char&c:v)if(c=='\n'||c=='\r')c=' ';return v;};
   std::error_code ec;fs::create_directories(config_dir(),ec);
   fs::path tmp=import_job_state_path();tmp+=".tmp";
   bool persisted=true;
   {std::ofstream f(tmp,std::ios::trunc);if(!f)persisted=false;
    else{f<<"state="<<import_job.state<<"\nstage="<<import_job.stage
     <<"\nstage_index="<<import_job.stage_index
     <<"\nvm_name="<<import_job.vm_name
     <<"\nos_kind="<<import_job.os_kind
     <<"\nsource_kind="<<import_job.source_kind
     <<"\nstarted_at="<<import_job.started
     <<"\nstage_started_at="<<import_job.stage_started
     <<"\nbytes_done="<<import_job.bytes_done
     <<"\nbytes_total="<<import_job.bytes_total
     <<"\ntitle="<<one(import_job.title)
     <<"\ndetail="<<one(import_job.detail)
     <<"\nerror="<<one(import_job.error)
     <<"\nresume_hint="<<one(import_job.resume_hint)
     <<"\ndest_dir="<<import_job.dest_dir<<"\n";
    f.close();persisted=static_cast<bool>(f);}}
   if(persisted){fs::rename(tmp,import_job_state_path(),ec);
    persisted=!ec;}
   // Parity item 253: a state file that never
   // landed loses the resume point a daemon
   // restart restores from; log it instead of
   // returning silently.
   {const std::string log=lsm::runtime::import_job_persist_log(persisted);
    if(!log.empty())daemon_log(log);}
 }
 void load_persisted_import_job(){
   std::ifstream f(import_job_state_path());if(!f)return;
   std::map<std::string,std::string> kv;std::string line;
   while(std::getline(f,line)){
     auto eq=line.find('=');if(eq==std::string::npos)continue;
     kv[line.substr(0,eq)]=line.substr(eq+1);}
   if(kv["vm_name"].empty()||kv["state"].empty())return;
   std::lock_guard<std::mutex> lk(import_job.mu);
   import_job.active=true;import_job.running=false;
   import_job.vm_name=kv["vm_name"];import_job.os_kind=kv["os_kind"];
   import_job.source_kind=kv["source_kind"];
   import_job.stage=kv["stage"].empty()?"preflight":kv["stage"];
   try{import_job.stage_index=std::stoi(kv["stage_index"]);}catch(...){}
   try{import_job.started=std::stoll(kv["started_at"]);}catch(...){}
   try{import_job.stage_started=std::stoll(kv["stage_started_at"]);}catch(...){}
   try{import_job.bytes_done=std::stoull(kv["bytes_done"]);}catch(...){}
   try{import_job.bytes_total=std::stoull(kv["bytes_total"]);}catch(...){}
   import_job.title=kv["title"];import_job.detail=kv["detail"];
   import_job.error=kv["error"];import_job.resume_hint=kv["resume_hint"];
   import_job.dest_dir=kv["dest_dir"];
   import_job.input_locked=false;import_job.qemu_visible=false;
   if(kv["state"]=="ready"){
     import_job.state="ready";import_job.ready=true;import_job.failed=false;
     import_job.stage="done";import_job.stage_index=10;import_job.percent=100;
   }else if(kv["state"]=="failed"){
     import_job.state="failed";import_job.failed=true;import_job.ready=false;
     import_job.resumable=true;import_job.percent=-1;
   }else{
     // Was running when lsmd stopped: interrupted, not installing.
     import_job.state="failed";import_job.failed=true;import_job.ready=false;
     import_job.resumable=true;import_job.percent=-1;
     import_job.title="Install interrupted";
     if(import_job.error.empty())
       import_job.error="lsmd stopped while the install was running; "
                        "the partial VM folder was kept.";
     import_job.detail=import_job.error;
     if(import_job.resume_hint.empty())
       import_job.resume_hint=lsm::runtime::install_resume_hint(
           import_job.os_kind,import_job.stage);
   }
 }
 void append_install_log(const std::string& vm,const std::string& line){
   std::error_code ec;fs::create_directories(fs::path(root)/"logs",ec);
   std::ofstream f(fs::path(root)/"logs"/("install-"+vm+".log"),
                   std::ios::app);
   if(f)f<<line<<"\n";
 }
 std::string import_progress_json(){
   std::lock_guard<std::mutex> lk(import_job.mu);
   int64_t now=static_cast<int64_t>(std::time(nullptr));
   // Shared with Windows (parity item 182);
   // the dest_dir measurement is unchanged.
   uint64_t bytes=lsm::runtime::setup_progress_import_bytes_done(
       import_job.bytes_done,import_job.dest_dir,import_job.bytes_total);
   lsm::runtime::TemporaryCsrState cst;
   bool pending=lsm::runtime::load_temporary_csr_state(root,cst)&&cst.temporary;
   // Percent only from measured bytes or the terminal ready state.
   int pct=import_job.ready?100:lsm::runtime::measured_stage_percent(
       import_job.stage_index,bytes,import_job.bytes_total);
   // Shared with Windows (parity item 96); the
   // JSON bytes are unchanged.
   lsm::runtime::SetupProgressAnswer a;
   a.state=import_job.state;a.percent=pct;
   a.stage=import_job.stage;
   a.stage_index=import_job.stage_index;
   a.stage_count=10;
   a.stage_total=lsm::runtime::kInstallStageTotal;
   a.stage_percent=pct;
   a.bytes_done=bytes;a.bytes_total=import_job.bytes_total;
   a.detail=import_job.detail;
   a.resume_hint=import_job.resume_hint;
   a.input_locked=import_job.input_locked;
   a.qemu_visible=import_job.qemu_visible;
   a.os_kind=import_job.os_kind;
   a.elapsed_sec=import_job.started?std::max<int64_t>(0,now-import_job.started):0;
   a.stage_elapsed_sec=import_job.stage_started?std::max<int64_t>(0,now-import_job.stage_started):0;
   a.started_epoch=import_job.started;
   a.stage_started_at=import_job.stage_started;
   a.resumable=import_job.resumable;
   a.title=import_job.title;a.error=import_job.error;
   a.busy=import_job.running;
   a.vm_exists=any_vm_installed();
   a.job_vm_exists=fs::exists(vm_dir_for(import_job.vm_name)/"disk.qcow2");
   a.platform="linux";a.vm_name=import_job.vm_name;
   a.runtime_vm_name=cfg.name;
   a.csr_pending_restore=pending;
   a.import_mode=true;a.escape_cr=true;
   return lsm::runtime::setup_progress_json(a);
 }
 void import_set(int stage_index,const std::string& stage,const std::string& title,
                 const std::string& detail=""){
   {
     std::lock_guard<std::mutex> lk(import_job.mu);
     auto norm=lsm::runtime::normalize_install_stage(stage);
     std::string name=norm.index>0?norm.name:stage;
     int index=norm.index>0?norm.index:stage_index;
     if(import_job.stage!=name){
       import_job.stage_started=static_cast<int64_t>(std::time(nullptr));
       import_job.bytes_done=0;import_job.bytes_total=0;}
     import_job.stage_index=index;import_job.stage=name;
     import_job.title=title;import_job.detail=detail;
     if(import_job.running&&import_job.state=="preparing"&&index>=2)
       import_job.state="installing";
   }
   persist_import_job();
 }

 // Preflight: refuse before any stage/job state when the destination
 // storage cannot hold the import. Returns required/free via error text.
 bool import_capacity_ok(uint64_t required,std::string&error){
   lsm::runtime::StorageInfo info;std::string e;
   if(!lsm::runtime::inspect_storage_path(root,info,e)){
     error="Storage location cannot be used: "+e;return false;}
   uint64_t need=required+(64ull<<20);
   if(info.free_bytes<need){
     auto gb=[](uint64_t b){char buf[64];snprintf(buf,sizeof buf,"%.1f GB",b/1e9);return std::string(buf);};
     error="Not enough free space for this import: needs about "+gb(need)+
       " but only "+gb(info.free_bytes)+" is free at "+root+
       (info.is_tmpfs?" ("+info.filesystem_type+", RAM-backed)":"")+
       ". Change the storage location to a folder on a disk with enough space, then try again. The import was not started.";
     return false;
   }
   return true;
 }
 bool start_vm_import(const std::string& body,std::string& error){
   std::string path=json_string(body,"path");
   std::string source_name=json_string(body,"source_vm_name");
   std::vector<lsm::runtime::VmImportCandidate> candidates;
   if(!lsm::runtime::vm_import_inspect(path,candidates,error))return false;
   const lsm::runtime::VmImportCandidate* chosen=nullptr;
   for(auto&c:candidates)if(source_name.empty()||c.name==source_name){chosen=&c;break;}
   if(!chosen){error="Choose which VM to import from that LSM root.";return false;}
   if(candidates.size()>1&&source_name.empty()){
     error="That LSM root contains "+std::to_string(candidates.size())+
           " VMs; choose one to import.";return false;}
   lsm::runtime::VmImportCandidate cand=*chosen;
   if(!cand.error.empty()){error=cand.error;return false;}
   if(cand.running){error="Source VM '"+cand.name+"' appears to be running; stop it before importing.";return false;}
   std::string name=json_string(body,"vm_name");if(name.empty())name=cand.name;
   long long cpus=json_ll(body,"cpus",cand.cpus>0?cand.cpus:settings.cpus);
   long long memory=json_ll(body,"memory_mib",cand.memory_mib>0?cand.memory_mib:settings.ram_mb);
   std::string display=json_string(body,"display_mode");
   if(display.empty())display=!cand.display_mode.empty()?cand.display_mode:settings.display_mode;
   bool agent_iso=lsm::runtime::vm_import_agent_iso_from_body(body,cand.agent_iso_mounted); // parity item 172
   lsm::runtime::CsrOptions csr;
   if(!lsm::runtime::parse_csr_options_json(body,csr,error))return false;
   // Shared with Windows (parity item 158); the validation/busy
   // order and wording are unchanged, and the busy inputs are
   // still read only once validation passes.
   const bool import_valid_name=valid_vm_name(name);
   const bool import_resources_ok=cpus>=1&&cpus<=64&&memory>=1024&&memory<=262144;
   const bool import_display_ok=display=="window"||display=="desktop";
   const bool import_setup_busy=import_valid_name&&import_resources_ok&&
       import_display_ok&&provisioner.busy();
   bool import_busy=false;
   if(import_valid_name&&import_resources_ok&&import_display_ok&&
      !import_setup_busy){
     std::lock_guard<std::mutex> lk(import_job.mu);
     import_busy=import_job.running;}
   const auto import_gate=lsm::runtime::vm_import_gate(
       import_valid_name,import_resources_ok,import_display_ok,
       import_setup_busy,import_busy);
   if(!import_gate.proceed){error=import_gate.error;return false;}
   if(fs::exists(vm_dir_for(name)/"vm.toml")){
     error="VM '"+name+"' already exists and was not modified; choose another VM name.";return false;}
   if(show_running(vm_show(name))){error="Stop VM '"+name+"' before importing into it.";return false;}
   if(!import_capacity_ok(cand.total_bytes,error))return false;
   if(import_thread.joinable())import_thread.join();
   {
     std::lock_guard<std::mutex> lk(import_job.mu);
     import_job.active=true;import_job.failed=false;import_job.ready=false;
     import_job.resumable=false;import_job.stage_index=1;import_job.percent=-1;import_job.state="preparing";
     import_job.stage="preflight";import_job.error.clear();import_job.running=true;import_job.source_kind="vm";
     import_job.os_kind="import";import_job.resume_hint.clear();import_job.bytes_done=0;
     import_job.bytes_total=cand.total_bytes;
     import_job.input_locked=false;import_job.qemu_visible=false;
     import_job.vm_name=name;import_job.dest_dir=lsm::runtime::setup_progress_import_dest_dir("vm",vm_dir_for(name).string());
     import_job.started=import_job.stage_started=static_cast<int64_t>(std::time(nullptr));
     import_job.title="Checking the LSM VM";
     import_job.detail=cand.name+" · disk, OpenCore, firmware and settings; source VM is never modified";
   }
   import_thread=std::thread([this,cand,name,cpus,memory,display,agent_iso,csr]{
     auto fail=[this](const std::string& why){
       {
         std::lock_guard<std::mutex> lk(import_job.mu);
         import_job.running=false;import_job.failed=true;import_job.state="failed";
         import_job.title="Import failed";import_job.detail=why;import_job.error=why;
         import_job.resumable=true;import_job.input_locked=false;
         import_job.qemu_visible=false;
         import_job.resume_hint="Fix the cause and retry the import; "
             "the source is never modified.";
       }
       persist_import_job();
     };
     import_set(2,"inspect","Inspecting the LSM VM",
                cand.disk_format+" disk · "+std::to_string(cand.cpus)+" CPUs · "+
                std::to_string(cand.memory_mib)+" MiB");
     import_set(3,"copy","Copying the VM",
                "Copying disk, OpenCore/SMBIOS, OVMF/NVRAM and settings; the source VM stays unchanged");
     lsm::runtime::VmImportOptions opt;
     opt.dest_name=name;opt.cpus=static_cast<int>(cpus);
     opt.memory_mib=static_cast<int>(memory);opt.ssh_port=cfg.ssh_forward_port;
     opt.display_mode=display;
     opt.progress=[this](const std::string& line){
       import_set(4,"vm-create","Repairing LSM runtime components",line);
     };
     lsm::runtime::VmImportResult res;std::string err;
     if(!lsm::runtime::vm_import_copy(cand,root,opt,res,err)){fail(err);return;}
     {std::lock_guard<std::recursive_mutex> state_lk(state_mu);
      settings.current_vm=name;settings.cpus=static_cast<uint32_t>(cpus);
      settings.ram_mb=static_cast<uint32_t>(memory);settings.display_mode=display;
      save_settings();build_cfg();}
     update_env_file("LSM_VM_NAME",name);
     if(display=="desktop")compositor.set_windows_visible(false);
     import_set(5,"opencore","Applying OpenCore options",
                csr.temporary?"csr/boot-args apply temporarily and are restored after first boot"
                              :"csr/boot-args kept by explicit choice");
     {lsm::runtime::TemporaryCsrState cst;std::string cerr;
      std::string oc=(vm_dir_for(name)/"opencore.qcow2").string();
      if(!lsm::runtime::apply_temporary_csr(root,name,oc,csr,cst,cerr)){
        fail("Could not apply the selected OpenCore csr options: "+cerr);return;}}
     import_set(6,"agent-iso","Preparing guest integration",
                agent_iso?"Building and mounting the guest-agent ISO for first boot"
                         :"Guest-agent ISO skipped by choice");
     std::string iso_note;
     if(agent_iso){
       fs::path script=exe_dir()/".."/"share"/"lsm"/"agent-iso.sh";
       if(!fs::exists(script))script=fs::path(root)/"share"/"lsm"/"agent-iso.sh";
       if(!fs::exists(script))script=fs::path(lsm::core::linux_home_dir())/".local/share/lsm/agent-iso.sh";
       if(!fs::exists(script))iso_note="agent-iso.sh is not installed; mount it later from VM Settings.";
       else{std::string out;
         int rc=run_argv({"/bin/sh","-c","LSM_ROOT=\"$1\" LSM_VM_NAME=\"$2\" sh \"$3\" mount",
                          "lsm-agent-iso",root,name,script.string()},&out);
         if(rc!=0)iso_note="Agent ISO mount failed (retry from VM Settings): "+out;}
     }
     import_set(7,"first-boot","Preparing first boot","Registering the imported VM for its first start");
     import_set(8,"vm-check","Checking the VM","Imported LSM VM registered as '"+name+"'");
     std::string mark_err;
     // Parity item 253: log a failed imported-origin
     // record instead of discarding it.
     {const std::string log=lsm::runtime::imported_origin_mark_log(
        name,lsm::runtime::mark_imported_install(root,mark_err),mark_err);
      if(!log.empty())daemon_log(log);}
     import_set(9,"guest-sync","Guest integration","Imported VM registered; guest integration runs on first boot");
     {std::string shortcut,shortcut_err;
      // Parity item 256: log a Manager shortcut that did
      // not land instead of discarding it.
      if(!lsm::runtime::create_manager_desktop_shortcut(shortcut,shortcut_err))
        daemon_log(lsm::runtime::manager_shortcut_persist_log(
            "importing "+name,shortcut_err));}
     {std::lock_guard<std::mutex> lk(import_job.mu);
      import_job.running=false;import_job.ready=true;import_job.state="ready";
      import_job.stage_index=10;import_job.stage="done";import_job.percent=100;
      import_job.input_locked=false;import_job.qemu_visible=false;
      import_job.error.clear();import_job.resume_hint.clear();
      import_job.title="Imported LSM VM is ready";
      import_job.detail=res.note+" Boot it from Mac Apps or VM Settings. "+iso_note;}
     persist_import_job();
   });
   return true;
 }

 // Additional-VM install catalog: every macOS LSM knows about, with
 // an honest support level. Planned versions are listed (with the
 // Apple-official route and the missing pieces) but not installable.
 std::string vm_install_catalog_json(){
   build_cfg();
   std::vector<std::string> existing=vm_names();
   lsm::runtime::StorageInfo info;std::string serr;
   lsm::runtime::inspect_storage_path(root,info,serr);
   // Shared with Windows (parity item 115);
   // field order and escaping are unchanged,
   // and Linux keeps its root-aware Golden
   // Gate required-bytes figure.
   return lsm::runtime::vm_install_catalog_json(
       info.free_bytes,root,existing,
       lsm::runtime::goldengate_required_bytes(root,info.free_bytes));
 }
 int allocate_ssh_port(){
   std::set<int> used;
   for(auto&name:vm_names()){
     std::string toml=read_file(vm_dir_for(name)/"vm.toml");
     std::string v=toml_value(toml,"ssh_port");
     try{if(!v.empty())used.insert(std::stoi(v));}catch(...){}
   }
   for(int port=2222;port<65536;++port)
     if(!used.count(port))return port;
   return 0;
 }
 // Start installing an additional VM. Tahoe reuses the fresh-install
 // provisioner pointed at the new VM; Golden Gate runs the configured
 // self-installer command as a background job with the same progress
 // shape. Existing VMs are never modified.
 bool start_vm_install(const std::string& body,std::string& error,std::string& vm_name_out){
   // Installs show the QEMU window (physical input locked); the
   // installer child inherits lsmd's environment, so recover the
   // graphical session first or the boot driver falls back to
   // -display none when lsmd was started detached.
   recover_graphical_env();
   build_cfg();
   std::string os_text=json_string(body,"os");
   lsm::runtime::VmOsKind kind;
   if(!lsm::runtime::parse_vm_os_kind(os_text,kind)){
     error="Choose an OS: tahoe, goldengate, or a catalog id from /api/vm/install/catalog.";
     return false;}
   // Shared with Windows (parity item 154);
   // order and wording unchanged, and
   // storage is still inspected only when
   // nothing is running.
   const bool setup_busy=provisioner.busy();
   bool import_busy=false;
   if(!setup_busy){std::lock_guard<std::mutex> lk(import_job.mu);
    import_busy=import_job.running;}
   lsm::runtime::StorageInfo info;std::string serr;
   const bool storage_ok=
       setup_busy||import_busy||
       lsm::runtime::inspect_storage_path(root,info,serr);
   const auto gate=lsm::runtime::vm_install_gate(
       setup_busy,import_busy,storage_ok,serr);
   if(!gate.proceed){error=gate.error;return false;}
   // Golden Gate resume: assembly finished but account creation (or a
   // later step) failed, leaving assembled disk + work disk and no
   // opencore.qcow2 yet. Re-entering the account settings resumes at
   // account creation instead of refusing the existing VM or redoing
   // the ~90 minute assembly.
   bool gg_resume=false;
   if(kind==lsm::runtime::VmOsKind::GoldenGate){
     std::string want=json_string(body,"vm_name");
     fs::path dir=vm_dir_for(want);
     gg_resume=lsm::runtime::goldengate_resume_eligible(
         valid_vm_name(want),fs::exists(dir/"disk.qcow2"),
         fs::exists(dir/"work.qcow2"),fs::exists(dir/"vm.toml"),
         fs::exists(dir/"opencore.qcow2"));
   }
   auto check=gg_resume
       ?lsm::runtime::VmInstallCheck{true,json_string(body,"vm_name"),0,""}
       :lsm::runtime::check_vm_install(
           kind,json_string(body,"vm_name"),vm_names(),info.free_bytes,
           kind==lsm::runtime::VmOsKind::GoldenGate
               ?lsm::runtime::goldengate_required_bytes(root,info.free_bytes):0);
   if(!check.ok){error=check.error;return false;}
   vm_name_out=check.vm_name;
   if(kind==lsm::runtime::VmOsKind::Tahoe){
     bool accepted=lsm::runtime::daemon_license_accepted(body); // parity item 135
     lsm::runtime::FreshInstallSettings fresh;
     if(!lsm::runtime::parse_fresh_install_settings_json(body,fresh,error))return false;
     lsm::runtime::CsrOptions csr;
     if(!lsm::runtime::parse_csr_options_json(body,csr,error)){
       fresh.wipe_password();return false;}
     bool ok=provisioner.begin_additional(check.vm_name,accepted,std::move(fresh),
                                         csr,allocate_ssh_port(),error);
     if(ok){std::lock_guard<std::mutex> lk(import_job.mu);
       import_job.active=false;import_job.running=false;
       import_job.failed=false;import_job.ready=false;
       import_job.input_locked=false;import_job.qemu_visible=false;}
     return ok;
   }
   if(kind!=lsm::runtime::VmOsKind::GoldenGate){
     // No automated install route for legacy releases yet. Guard
     // explicitly: falling through would run the Golden Gate
     // self-installer for e.g. a promoted Mojave catalog entry.
     error=std::string(lsm::runtime::vm_os_info(kind).label)+
         " cannot be installed by LSM yet (no automated install "
         "route). See /api/vm/install/catalog.";
     return false;
   }
   // Golden Gate (experimental): same user-chosen account/locale as a
   // Tahoe fresh install. The password goes only into the 0700 offline
   // payload (erased after assembly); the installer command line and
   // logs carry just the payload path.
   bool accepted=lsm::runtime::daemon_license_accepted(body); // parity item 135
   if(!accepted){
     error="Apple's license must be accepted before macOS can be installed.";
     return false;}
   lsm::runtime::FreshInstallSettings fresh;
   if(!lsm::runtime::parse_fresh_install_settings_json(body,fresh,error))
     return false;
   std::string payload;
   if(!lsm::runtime::prepare_fresh_install_payload(root,fresh,payload,error)){
     fresh.wipe_password();return false;}
   fresh.wipe_password();
   // Disk placement follows capacity: root VM folder normally, large
   // secondary mount when the root cannot hold the assembled target.
   fs::path disk=gg_resume?vm_dir_for(check.vm_name)/"disk.qcow2"
       :fs::path(lsm::runtime::goldengate_disk_path(
           root,check.vm_name,info.free_bytes));
   std::string cmd=lsm::runtime::goldengate_install_command(
       root,exe_dir().string(),check.vm_name,disk.string(),payload);
   if(gg_resume&&cmd.find("goldengate-install.sh")!=std::string::npos)
     cmd+=" --resume-account";
   if(!cmd.empty()){
     // Assembly sizing from host resources minus other running VMs
     // (Tahoe keeps running beside the assembly).
     // Shared with Windows (parity item 197): the
     // running other VMs' vm.toml totals are summed
     // by other_vm_install_resources; the values
     // gathered and the log line are unchanged.
     std::vector<lsm::runtime::OtherVmInstallResourcesInput> other_vms;
     for(auto&other:vm_names()){
       std::string toml=read_file(vm_dir_for(other)/"vm.toml");
       other_vms.push_back({other,show_running(vm_show(other)),
           toml_value(toml,"cpus"),toml_value(toml,"memory_mib")});
     }
     auto other_res=lsm::runtime::other_vm_install_resources(
         check.vm_name,other_vms);
     int other_cpus=other_res.cpus;uint64_t other_mem=other_res.memory_mib;
     uint64_t host_mem=0;
     {std::ifstream f("/proc/meminfo");std::string k,unit;uint64_t kb=0;
      while(f>>k>>kb>>unit)if(k=="MemTotal:"){host_mem=kb/1024;break;}}
     auto res=lsm::runtime::choose_install_resources(
         std::thread::hardware_concurrency(),host_mem,other_cpus,other_mem);
     cmd="LSM_GG_CPUS="+std::to_string(res.cpus)+
         " LSM_GG_MEMORY_MIB="+std::to_string(res.memory_mib)+" "+cmd;
     daemon_log("goldengate assembly resources: "+std::to_string(res.cpus)+
         " vCPU, "+std::to_string(res.memory_mib)+" MiB (other VMs "+
         std::to_string(other_cpus)+" vCPU/"+std::to_string(other_mem)+" MiB)");
   }
   if(cmd.empty()){
     lsm::runtime::erase_fresh_install_payload(root);
     error=lsm::runtime::goldengate_not_configured_error(
         "LSM_GOLDENGATE_INSTALL_CMD","share/lsm/goldengate-install.sh");
     return false;}
   {
     lsm::runtime::FreshInstallState st;st.origin="fresh";
     st.phase="installing";st.settings=fresh;st.settings.password.clear();
     st.os_kind="goldengate";st.stage_index=1;st.stage_name="preflight";
     st.started_at=st.stage_started_at=
         static_cast<int64_t>(std::time(nullptr));
     std::string e;lsm::runtime::save_fresh_install_state(
         root,check.vm_name,st,e);
   }
   if(import_thread.joinable())import_thread.join();
   {
     std::lock_guard<std::mutex> lk(import_job.mu);
     import_job.active=true;import_job.failed=false;import_job.ready=false;
     import_job.resumable=true;import_job.running=true;
     import_job.stage_index=1;import_job.percent=-1;import_job.state="preparing";
     import_job.stage="preflight";import_job.source_kind="goldengate";
     import_job.os_kind="goldengate";import_job.resume_hint.clear();
     import_job.bytes_done=0;import_job.bytes_total=0;
     import_job.input_locked=true;import_job.qemu_visible=false;
     import_job.vm_name=check.vm_name;
     import_job.dest_dir=disk.parent_path().string();
     import_job.started=import_job.stage_started=
         static_cast<int64_t>(std::time(nullptr));
     import_job.title="Installing macOS Golden Gate";
     import_job.detail="Running the Golden Gate self-installer for '"+check.vm_name+"'";
     import_job.error.clear();
   }
   persist_import_job();
   append_install_log(check.vm_name,"=== Golden Gate install started "+
       std::to_string(static_cast<int64_t>(std::time(nullptr)))+" ===");
   std::string name=check.vm_name;
   import_thread=std::thread([this,cmd,name,disk,fresh]{
     import_set(5,"macos-install","Installing macOS Golden Gate",
                "Assembly runs in the background; existing VMs keep running");
     std::string out;
     int rc=run_argv_stream({"/bin/sh","-c",cmd},&out,[this,name](const std::string& line){
       append_install_log(name,line);
       auto prog=lsm::runtime::parse_install_progress_line(line);
       if(!prog.valid)return;
       {
         std::lock_guard<std::mutex> lk(import_job.mu);
         if(prog.stage.index>0&&import_job.stage!=prog.stage.name){
           import_job.stage_started=static_cast<int64_t>(std::time(nullptr));
           import_job.bytes_done=0;import_job.bytes_total=0;}
         if(prog.stage.index>0){
           import_job.stage=prog.stage.name;
           import_job.stage_index=prog.stage.index;}
         if(prog.bytes_done)import_job.bytes_done=prog.bytes_done;
         if(prog.bytes_total)import_job.bytes_total=prog.bytes_total;
         if(prog.has_input_locked)import_job.input_locked=prog.input_locked;
         if(prog.has_qemu_visible)import_job.qemu_visible=prog.qemu_visible;
         if(!prog.current_activity.empty())
           import_job.detail=prog.current_activity;
         if(import_job.state=="preparing")import_job.state="installing";
       }
       persist_import_job();
     });
     // The offline payload (password) never outlives assembly.
     lsm::runtime::erase_fresh_install_payload(root);
     append_install_log(name,"=== installer exited rc="+std::to_string(rc)+" ===");
     auto finish_job=[this,name,fresh](bool ok,std::string title,
                                       std::string detail){
       if(!ok){
         // A verified-ready install stays ready: a late failure
         // (e.g. stopping the VM after verification) must not
         // overwrite phase="ready" with a failed install.
         lsm::runtime::FreshInstallState cur;
         if(lsm::runtime::load_fresh_install_state(root,name,cur)&&
            cur.phase=="ready"){
           ok=true;
           title="macOS Golden Gate is ready";
           detail="VM '"+name+"' installed and verified ready. "
                  "Warning: "+detail;
         }
       }
       std::string stage;int stage_index=0;int64_t started=0,stage_started=0;
       {
         std::lock_guard<std::mutex> lk(import_job.mu);
         import_job.running=false;
         import_job.input_locked=false;import_job.qemu_visible=false;
         import_job.title=title;import_job.detail=detail;
         if(ok){
           import_job.ready=true;import_job.failed=false;
           import_job.state="ready";import_job.stage="done";
           import_job.stage_index=10;import_job.percent=100;
           import_job.error.clear();import_job.resume_hint.clear();
         }else{
           import_job.failed=true;import_job.ready=false;
           import_job.state="failed";import_job.percent=-1;
           import_job.error=detail;
           import_job.resume_hint=lsm::runtime::install_resume_hint(
               "goldengate",import_job.stage);
         }
         stage=import_job.stage;stage_index=import_job.stage_index;
         started=import_job.started;stage_started=import_job.stage_started;
       }
       persist_import_job();
       if(!ok){
         // Never leave phase="installing" behind a failure.
         lsm::runtime::FreshInstallState st;st.origin="fresh";
         st.phase="failed";st.settings=fresh;st.settings.password.clear();
         st.last_error=detail;st.os_kind="goldengate";
         st.stage_index=stage_index;st.stage_name=stage;
         st.current_activity=detail;
         st.resume_hint=lsm::runtime::install_resume_hint("goldengate",stage);
         st.started_at=started;st.stage_started_at=stage_started;
         std::string e;lsm::runtime::save_fresh_install_state(root,name,st,e);
       }
       append_install_log(name,std::string("=== job ")+
           (ok?"ready":"failed")+": "+title+" ===");
     };
     if(rc==0&&fs::exists(disk)){
       int ssh_port=0;
       try{ssh_port=std::stoi(toml_value(
           read_file(disk.parent_path()/"vm.toml"),"ssh_port"));}catch(...){}
       if(ssh_port<=0)ssh_port=allocate_ssh_port();
       std::string finish_error,grant_status;
       bool finished=provisioner.finish_goldengate_first_boot(
           name,disk.parent_path().string(),ssh_port,fresh,
           [this](int,const std::string& stage,
                  const std::string& detail){
             auto norm=lsm::runtime::normalize_install_stage(stage);
             {
               std::lock_guard<std::mutex> lk(import_job.mu);
               if(norm.index>0){
                 if(import_job.stage!=norm.name)
                   import_job.stage_started=
                       static_cast<int64_t>(std::time(nullptr));
                 import_job.stage=norm.name;import_job.stage_index=norm.index;}
               import_job.title="Finishing macOS Golden Gate";
               import_job.detail=detail;
               import_job.input_locked=true;import_job.qemu_visible=true;
             }
             persist_import_job();
           },finish_error,grant_status);
       if(finished){
         finish_job(true,"macOS Golden Gate is ready",
             lsm::runtime::goldengate_ready_detail(name,fresh.username,
                                                   grant_status));
       }else{
         finish_job(false,"Golden Gate first-boot verification failed",
             lsm::runtime::goldengate_first_boot_failed_detail(finish_error));
       }
     }else{
       std::string tail=out.size()>2000?out.substr(out.size()-2000):out;
       finish_job(false,"Golden Gate install failed",
           lsm::runtime::goldengate_installer_failed_detail(rc,tail));
     }
   });
   return true;
 }
 bool start_import(const std::string& body,std::string& error){
   std::string source_kind=json_string(body,"source_kind");
   std::string source_path=json_string(body,"path");
   std::error_code sec;
   if(source_kind=="vm"||fs::is_directory(fs::path(source_path),sec))
     return start_vm_import(body,error);
   std::string path=json_string(body,"path");
   std::string name=json_string(body,"vm_name");
   long long cpus=json_ll(body,"cpus",settings.cpus);
   long long memory=json_ll(body,"memory_mib",settings.ram_mb);
   std::string display=json_string(body,"display_mode");
   if(display.empty())display=settings.display_mode;
   bool agent_iso=lsm::runtime::vm_import_agent_iso_from_body(body,true); // parity item 172
   lsm::runtime::CsrOptions csr;
   if(!lsm::runtime::parse_csr_options_json(body,csr,error))return false;
   if(path.empty()){error=lsm::runtime::vm_import_no_path_error();return false;}
   if(name.empty())name=cfg.name;
   // Shared with Windows (parity item 158); the validation/busy
   // order and wording are unchanged, and the busy inputs are
   // still read only once validation passes.
   const bool import_valid_name=valid_vm_name(name);
   const bool import_resources_ok=cpus>=1&&cpus<=64&&memory>=1024&&memory<=262144;
   const bool import_display_ok=display=="window"||display=="desktop";
   const bool import_setup_busy=import_valid_name&&import_resources_ok&&
       import_display_ok&&provisioner.busy();
   bool import_busy=false;
   if(import_valid_name&&import_resources_ok&&import_display_ok&&
      !import_setup_busy){
     std::lock_guard<std::mutex> lk(import_job.mu);
     import_busy=import_job.running;}
   const auto import_gate=lsm::runtime::vm_import_gate(
       import_valid_name,import_resources_ok,import_display_ok,
       import_setup_busy,import_busy);
   if(!import_gate.proceed){error=import_gate.error;return false;}
   lsm::runtime::DiskImageInfo info;
   if(!lsm::runtime::disk_inspect(path,info,error))return false;
   fs::path vm_dir=vm_dir_for(name);
   bool vm_exists=fs::exists(vm_dir/"vm.toml");
   bool resume=fs::exists(vm_dir/"imported"/(name+".qcow2"))||
               fs::exists(vm_dir/"lsm-import-state.conf");
   if(vm_exists&&!resume){
     error="VM '"+name+"' already exists and was not created by this import. "
           "It was not modified; choose another VM name.";
     return false;
   }
   if(show_running(vm_show(name))){error="Stop VM '"+name+"' before importing into it.";return false;}
   uint64_t required=std::max(info.virtual_bytes,info.file_bytes);
   if(info.gzip_compressed)required=std::max(required,info.uncompressed_bytes);
   if(!resume&&!import_capacity_ok(required,error))return false;
   if(import_thread.joinable())import_thread.join();
   {
     std::lock_guard<std::mutex> lk(import_job.mu);
     import_job.active=true;import_job.failed=false;import_job.ready=false;
     import_job.resumable=false;import_job.stage_index=1;import_job.percent=-1;import_job.state="preparing";
     import_job.stage="preflight";import_job.title.clear();import_job.detail.clear();
     import_job.error.clear();import_job.running=true;import_job.state="preparing";import_job.source_kind="disk";
     import_job.os_kind="import";import_job.resume_hint.clear();import_job.bytes_done=0;
     import_job.bytes_total=required;
     import_job.input_locked=false;import_job.qemu_visible=false;
     import_job.vm_name=name;
     import_job.dest_dir=lsm::runtime::setup_progress_import_dest_dir("disk",vm_dir.string());
     import_job.started=import_job.stage_started=static_cast<int64_t>(std::time(nullptr));
     import_job.title="Checking the disk image";
   }
   import_thread=std::thread([this,path,name,cpus,memory,display,agent_iso,csr,info]{
     auto fail=[this](const std::string& why){
       {
         std::lock_guard<std::mutex> lk(import_job.mu);
         import_job.running=false;import_job.failed=true;import_job.state="failed";
         import_job.title="Import failed";import_job.detail=why;import_job.error=why;
         import_job.resumable=true;import_job.input_locked=false;
         import_job.qemu_visible=false;
         import_job.resume_hint="Fix the cause and retry the import; "
             "the source is never modified.";
       }
       persist_import_job();
     };
     fs::path vm_dir=vm_dir_for(name);
     fs::path dest=vm_dir/"imported";
     std::error_code ec;fs::create_directories(dest,ec);
     import_set(2,"inspect","Inspecting the disk image",
                info.format+" · "+info.classification+" · source image is never modified");
     lsm::runtime::DiskImportResult res;std::string err;
     fs::path converted=dest/(name+".qcow2");
     if(fs::exists(converted)){
       res.mode_used="system";res.output_path=converted.string();
       res.note="Reusing the previously converted disk (resume).";
     }else{
       import_set(3,"convert","Converting the disk image",
                  "Copy-converting to qcow2; the source image stays unchanged");
       if(!lsm::runtime::disk_import(path,dest.string(),name,
             lsm::runtime::DiskImportMode::Auto,res,err)){fail(err);return;}
       if(res.mode_used=="data"){
         fail("This image was classified as a data disk, not a bootable macOS system disk. "+res.note);
         return;
       }
     }
     {
       // Parity item 274: same verified marker write as Windows;
       // a marker that never landed fails the job by VM name
       // instead of silently losing the resume point.
       fs::path state_file=vm_dir/"lsm-import-state.conf";
       std::string expected=lsm::runtime::import_state_content(
           path,res.output_path);
       fs::path tmp=state_file;tmp+=".tmp";
       bool written=false;
       {std::ofstream st(tmp,std::ios::trunc);st<<expected;st.close();
        written=static_cast<bool>(st);}
       std::error_code rec;
       if(written)fs::rename(tmp,state_file,rec);
       bool persisted=written&&!rec&&
           lsm::runtime::import_state_persisted(
               expected,read_file(state_file),true);
       if(!persisted){
         std::error_code cec;fs::remove(tmp,cec);
         fail(lsm::runtime::import_state_error(name,persisted));
         return;
       }
     }
     import_set(4,"vm-create","Creating the VM",
                "OpenCore, firmware and VM settings for '"+name+"'");
     if(!fs::exists(vm_dir/"vm.toml")){
       std::string out;
       int rc=provisioner.reims_argv({"create",name,"--macos","tahoe","--offline",
         "--memory",std::to_string(memory/1024)+"G","--cpus",std::to_string(cpus),
         "--ssh-port",std::to_string(cfg.ssh_forward_port),
         "--network","true","--audio","true"},&out);
       if(rc!=0){fail("LSM runtime create failed (code "+std::to_string(rc)+"): "+out);return;}
     }
     // Replace the freshly created empty disk with the imported one.
     // The empty disk is kept as disk.qcow2.pre-import, never deleted.
     fs::path disk=vm_dir/"disk.qcow2";
     if(fs::exists(disk)&&!fs::exists(vm_dir/"disk.qcow2.pre-import")){
       fs::rename(disk,vm_dir/"disk.qcow2.pre-import",ec);
       if(ec){fail("could not set aside the empty VM disk: "+ec.message());return;}
     }
     if(!fs::exists(disk)){
       fs::rename(res.output_path,disk,ec);
       if(ec){ // cross-device: copy then remove the converted file
         ec.clear();fs::copy_file(res.output_path,disk,ec);
         if(ec){fail("could not install the imported disk: "+ec.message());return;}
         fs::remove(res.output_path,ec);
       }
     }
     {std::string out;
      provisioner.reims_argv({"set",name,"--cpus",std::to_string(cpus),
        "--memory",std::to_string(memory)+"M",
        "--ssh-port",std::to_string(cfg.ssh_forward_port)},&out);}
     {std::lock_guard<std::recursive_mutex> state_lk(state_mu);
      settings.current_vm=name;settings.cpus=static_cast<uint32_t>(cpus);
      settings.ram_mb=static_cast<uint32_t>(memory);settings.display_mode=display;
      save_settings();
      // Parity item 253: the imported VM's
      // display_mode save was discarded; log a
      // failure naming the VM.
      {const std::string log=lsm::runtime::imported_display_mode_persist_log(
         name,display,save_vm_display_mode(name,display));
       if(!log.empty())daemon_log(log);}
      build_cfg();}
     update_env_file("LSM_VM_NAME",name);
     if(display=="desktop")compositor.set_windows_visible(false);
     import_set(5,"opencore","Applying OpenCore options",
                csr.temporary?"csr/boot-args apply temporarily and are restored after first boot"
                              :"csr/boot-args kept by explicit choice");
     {
       lsm::runtime::TemporaryCsrState cst;std::string cerr;
       std::string oc=(vm_dir/"opencore.qcow2").string();
       if(!lsm::runtime::apply_temporary_csr(root,name,oc,csr,cst,cerr)){
         fail("Could not apply the selected OpenCore csr options: "+cerr);return;
       }
     }
     import_set(6,"agent-iso","Preparing guest integration",
                agent_iso?"Building and mounting the guest-agent ISO for first boot"
                         :"Guest-agent ISO skipped by choice");
     std::string iso_note;
     if(agent_iso){
       fs::path script=exe_dir()/".."/"share"/"lsm"/"agent-iso.sh";
       if(!fs::exists(script))script=fs::path(root)/"share"/"lsm"/"agent-iso.sh";
       if(!fs::exists(script))script=fs::path(lsm::core::linux_home_dir())/".local/share/lsm/agent-iso.sh";
       if(!fs::exists(script))iso_note="agent-iso.sh is not installed; mount it later from VM Settings.";
       else{
         std::string out;
         int rc=run_argv({"/bin/sh","-c","LSM_ROOT=\"$1\" LSM_VM_NAME=\"$2\" sh \"$3\" mount",
                          "lsm-agent-iso",root,name,script.string()},&out);
         if(rc!=0)iso_note="Agent ISO mount failed (retry from VM Settings): "+out;
       }
     }
     import_set(7,"first-boot","Preparing first boot","Registering the imported VM for its first start");
     import_set(8,"vm-check","Checking the VM","Imported disk installed as the system disk");
     std::string mark_err;
     // Parity item 253: log a failed imported-origin
     // record instead of discarding it.
     {const std::string log=lsm::runtime::imported_origin_mark_log(
        name,lsm::runtime::mark_imported_install(root,mark_err),mark_err);
      if(!log.empty())daemon_log(log);}
     import_set(9,"guest-sync","Guest integration","Imported VM registered; guest integration runs on first boot");
     {
       std::string shortcut,shortcut_err;
       if(!lsm::runtime::create_manager_desktop_shortcut(shortcut,shortcut_err))
         daemon_log(lsm::runtime::manager_shortcut_persist_log(
             "importing "+name,shortcut_err));
     }
     {
       std::lock_guard<std::mutex> lk(import_job.mu);
       import_job.running=false;import_job.ready=true;import_job.state="ready";
       import_job.stage_index=10;import_job.stage="done";import_job.percent=100;
       import_job.input_locked=false;import_job.qemu_visible=false;
       import_job.error.clear();import_job.resume_hint.clear();
       import_job.title="Imported macOS is ready";
       import_job.detail=std::string("Boot it from Mac Apps or VM Settings. "
         "macOS does not auto-run the agent ISO: after login, double-click "
         "install.command on the LSM_AGENT volume, or use SSH. ")+
         (csr.temporary?"Temporary csr/boot-args are restored automatically after the first boot ends. ":"")+
         iso_note;
     }
     persist_import_job();
   });
   return true;
 }
 // Temporary csr for an imported VM: once the VM has been started and
 // stops again, restore the original csr/boot-args automatically.
 void csr_restore_tick(){
   // Per-VM SIP state: queued changes apply once stopped (before the
   // next start); temporary changes restore after one boot ends.
   std::vector<std::string> names=vm_names();
   lsm::runtime::TemporaryCsrState legacy;
   if(lsm::runtime::load_temporary_csr_state(root,legacy)&&
      std::find(names.begin(),names.end(),legacy.vm_name)==names.end())
     names.push_back(legacy.vm_name);
   for(auto& name:names){
     lsm::runtime::TemporaryCsrState st;
     if(!lsm::runtime::load_temporary_csr_state(root,name,st))continue;
     bool running=show_running(vm_show(name));
     if(running){
       if(st.temporary&&!st.pending_apply&&!st.boot_seen){
         st.boot_seen=true;std::string e;
         lsm::runtime::save_temporary_csr_state(root,st,e);
       }
       continue;
     }
     std::string e;bool applied=false;
     if(st.pending_apply||st.pending_restore){
       lsm::runtime::apply_pending_csr(root,name,e,applied);
       continue;
     }
     if(st.temporary&&st.boot_seen){
       bool restored=false;
       lsm::runtime::restore_temporary_csr(root,name,e,restored);
     }
   }
 }
 std::string handle(const std::string& method,const std::string& path,const std::string& query,std::string body,int& code,std::string& type){
   std::lock_guard<std::recursive_mutex> state_lk(state_mu);
   code=200;type="application/json; charset=utf-8";
   // Shared with Windows (parity item 112); the missing-file
   // code, type and body are unchanged.
   auto file_resp=[&](const std::string& name,const std::string& ct){
     std::string data=read_file(fs::path(ui_dir)/name);type=ct;
     if(data.empty()){code=lsm::runtime::kDaemonUiNotFoundCode;type=lsm::runtime::kDaemonUiNotFoundType;return lsm::runtime::daemon_ui_not_found_body(name);}return data;
   };
   if(method=="OPTIONS"){code=204;return {};}
   if(method=="GET"&&(path=="/"||path=="/index.html"))return file_resp("index.html","text/html; charset=utf-8");
   if(method=="GET"&&(path=="/setup"||path=="/setup.html"))return file_resp("setup.html","text/html; charset=utf-8");
   if(method=="GET"&&lsm::runtime::daemon_ui_is_file_path(path)){
     // Shared with Windows (parity item 112); the flat-name
     // rule, types and answers are unchanged.
     const auto ui=lsm::runtime::daemon_ui_file(path);
     if(ui.bad){code=lsm::runtime::kDaemonUiBadPathCode;return lsm::runtime::daemon_ui_bad_path_json();}
     return file_resp(ui.name,ui.content_type);
   }
   // Shared with Windows (parity item 131):
   // these read routes match on the path
   // alone, and the settings/share routes
   // below write on POST and read for every
   // other method; the answers are unchanged.
   if(path=="/api/health"&&lsm::runtime::daemon_route_any_method(path))return lsm::runtime::daemon_health_json(lsm::kLsmVersion,"linux");
   if(path=="/api/system"&&lsm::runtime::daemon_route_any_method(path))return lsm::core::host_report_to_json(lsm::core::probe_host_system(root));
   if(path=="/api/system/storage"&&lsm::runtime::daemon_route_any_method(path)){
     return lsm::runtime::system_storage_json(root,"unknown",false,false);
   }
   if(path=="/api/setup/plan"&&lsm::runtime::daemon_route_any_method(path)){
     build_cfg();
     auto p=provisioner.plan();
     lsm::runtime::StorageInfo sinfo;std::string serr;
     lsm::runtime::inspect_storage_path(root,sinfo,serr);
     // Shared with Windows (parity item 113);
     // field order, both readiness spellings
     // and escaping are unchanged, and Linux
     // still answers no drive kind/fast drive.
     lsm::runtime::SetupPlanAnswer plan;
     plan.platform="linux";
     plan.assets_error=p.assets_error;
     plan.ok=p.assets_error.empty();
     plan.error=p.assets_error;
     {lsm::runtime::FreshInstallState recorded;
      if(lsm::runtime::load_fresh_install_state(root,cfg.name,recorded)&&
         !recorded.settings.username.empty()){
        plan.has_recorded_settings=true;
        plan.recorded_username=recorded.settings.username;
        plan.recorded_display_name=recorded.settings.display_name;
        plan.recorded_language=recorded.settings.language;
        plan.recorded_region=recorded.settings.region;
        plan.recorded_keyboard=recorded.settings.keyboard;
        plan.recorded_timezone=recorded.settings.timezone;}}
     plan.reuse_installer=p.reuse_installer;
     plan.hypervisor_ready=p.whpx_ready;
     plan.macos_name=p.macos_name;
     plan.download_bytes=p.download_bytes;
     plan.disk_needed_bytes=p.disk_needed_bytes;
     plan.free_bytes=p.free_bytes;
     plan.drive=p.drive;
     plan.storage_path=root;
     plan.minutes=p.minutes;
     plan.vm_name=cfg.name;
     plan.cpus=settings.cpus;
     plan.memory_mib=settings.ram_mb;
     plan.display_mode=settings.display_mode;
     plan.storage_json=lsm::runtime::storage_info_json(sinfo);
     return lsm::runtime::setup_plan_json(plan);
   }
   if(method=="POST"&&path=="/api/setup/storage/validate"){
     std::string selected=json_string(body,"path");
     if(selected.empty()){code=400;return lsm::runtime::setup_storage_validate_empty_json();}
     lsm::runtime::StorageInfo info;std::string err;
     if(!lsm::runtime::inspect_storage_path(selected,info,err)){
       code=400;return lsm::runtime::setup_storage_validate_failed_json(err,
         lsm::runtime::storage_info_json(info));
     }
     return lsm::runtime::setup_storage_validate_ok_json(
       lsm::runtime::storage_info_json(info));
   }
   if(method=="POST"&&path=="/api/setup/storage"){
     std::string selected=json_string(body,"path");
     if(selected.empty()){
       // Fallback for non-Qt clients: external picker. The Qt Manager
       // uses its native dialog and posts the chosen path instead.
       selected=pick_path(true);
       if(selected.empty())
         return lsm::runtime::picker_cancelled_json(lsm::runtime::kStoragePickerCancelledErrorLinux);
     }
     std::string new_root,err;lsm::runtime::StorageInfo info;
     if(!switch_storage(selected,new_root,info,err)){code=409;return lsm::runtime::setup_storage_error_json(err);}
     // Parity item 177: info already
     // inspects new_root (prepare_storage_root),
     // the path answered as storage_path.
     return lsm::runtime::setup_storage_changed_json(
       lsm::runtime::setup_storage_changed_inspect_path(new_root),
       lsm::runtime::storage_info_json(info));
   }
   if(method=="POST"&&(path=="/api/setup/import/inspect"||path=="/api/vm/import/inspect")){
     std::string img=json_string(body,"path");
     if(img.empty()){code=400;return lsm::runtime::setup_import_inspect_empty_json();}
     std::error_code iec;
     if(fs::is_directory(fs::path(img),iec)){
       std::vector<lsm::runtime::VmImportCandidate> candidates;std::string err;
       if(!lsm::runtime::vm_import_inspect(img,candidates,err)){code=400;return lsm::runtime::setup_storage_error_json(err);}
       lsm::runtime::StorageInfo sinfo;std::string serr;
       lsm::runtime::inspect_storage_path(root,sinfo,serr);
       return lsm::runtime::setup_import_inspect_vm_folder_json(
         lsm::runtime::vm_import_candidates_json(candidates),
         lsm::runtime::storage_info_json(sinfo),root);
     }
     lsm::runtime::DiskImageInfo info;std::string err;
     if(!lsm::runtime::disk_inspect(img,info,err)){code=400;return lsm::runtime::setup_storage_error_json(err);}
     lsm::runtime::StorageInfo sinfo;std::string serr;
     lsm::runtime::inspect_storage_path(root,sinfo,serr);
     uint64_t required=std::max(info.virtual_bytes,info.file_bytes);
     if(info.gzip_compressed)required=std::max(required,info.uncompressed_bytes);
     return lsm::runtime::setup_import_inspect_disk_image_json(
       lsm::runtime::disk_info_json(info),required,
       lsm::runtime::storage_info_json(sinfo),root);
   }
   if(method=="POST"&&(path=="/api/setup/import"||path=="/api/vm/import")){
     build_cfg();std::string err;
     if(!start_import(body,err)){code=400;return err_json(err);}
     return ok_json(true,",\"mode\":\"import\"");
   }
   if(method=="POST"&&path=="/api/setup/csr/restore"){
     lsm::runtime::TemporaryCsrState st;
     if(!lsm::runtime::load_temporary_csr_state(root,st))
       return ok_json(true,",\"restored\":false,\"detail\":\"No temporary csr options are pending.\"");
     if(show_running(vm_show(st.vm_name))){
       code=409;return err_json("Stop the VM before restoring csr-active-config; "
         "temporary options are also restored automatically after the first boot ends.");
     }
     std::string err;bool restored=false;
     if(!lsm::runtime::restore_temporary_csr(root,err,restored)){code=409;return err_json(err);}
     return ok_json(true,std::string(",\"restored\":")+(restored?"true":"false"));
   }
   if(lsm::runtime::setup_progress_endpoint(path)&&lsm::runtime::daemon_route_any_method(path)){  // /api/provision/status alias (parity items 97, 133)
     if(provisioner.busy())return provisioner.to_json();
     bool import_active=false;int64_t import_started=0;
     {std::lock_guard<std::mutex> lk(import_job.mu);
      import_active=import_job.active;import_started=import_job.started;}
     // A finished job stays visible until the next job starts; the
     // newer of the import/GG record and the provisioner record wins
     // so a stale Golden Gate failure never masks a Tahoe result.
     auto snap=provisioner.snapshot();
     bool prov_job=snap.started_epoch>0&&
         (snap.state==lsm::runtime::ProvState::Ready||
          snap.state==lsm::runtime::ProvState::Failed);
     if(import_active&&(!prov_job||import_started>=snap.started_epoch))
       return import_progress_json();
     return provisioner.to_json();
   }
   if(method=="POST"&&(path=="/api/setup/begin"||path=="/api/provision/start")){
     bool accepted=lsm::runtime::daemon_license_accepted(body); // parity item 135
     lsm::runtime::FreshInstallSettings settings;std::string err;
     if(!lsm::runtime::parse_fresh_install_settings_json(body,settings,err)){code=400;return err_json(err);}
     lsm::runtime::CsrOptions csr;
     if(!lsm::runtime::parse_csr_options_json(body,csr,err)){
       settings.wipe_password();code=400;return err_json(err);
     }
     bool ok=provisioner.begin(accepted,std::move(settings),csr,err);
     // body holds the transient password; do not retain/log it.
     std::fill(body.begin(),body.end(),'\0');body.clear();body.shrink_to_fit();
     if(ok)return ok_json(true);code=400;return err_json(err);
   }
   if(method=="POST"&&path=="/api/setup/repair"){
     std::istringstream in(body);std::string vm_name=cfg.name;int port=cfg.ssh_forward_port;std::string v;int p=0;if(in>>v)vm_name=v;if(in>>p&&p>0&&p<65536)port=p;
     std::string err;if(provisioner.repair_first_boot(vm_name,port,err))return ok_json(true);code=400;return err_json(err);
   }
   if(method=="POST"&&path=="/api/guest/offline-repair"){
     build_cfg();
     std::string user=json_string(body,"user");
     // The connected agent knows its console user; hinting it keeps
     // the scoped guest-ssh config on the real account even when the
     // Recovery result file cannot come back through the payload.
     if(user.empty()&&bridge.agent_ready())user=bridge.guest_user();
     std::string err;
     if(provisioner.offline_agent_repair(cfg.name,cfg.ssh_forward_port,user,err))
       return lsm::runtime::offline_repair_started_json();
     code=400;return err_json(err);
   }
   if(path=="/api/guest/permissions"&&lsm::runtime::daemon_route_any_method(path)){
     int perm=bridge.screen_recording();
     int ax=bridge.accessibility();int post=bridge.post_event();
     std::string provisioning;
     {lsm::runtime::FreshInstallState st;
      if(lsm::runtime::load_fresh_install_state(root,st))provisioning=st.screen_recording;}
     std::string guidance;
     if(ax==0||post==0)
       guidance="Mouse/keyboard input needs Accessibility permission for lsm-guest-agent. "
         "Use Repair guest integration below: LSM restarts macOS into Recovery once and grants "
         "Accessibility/PostEvent automatically (no macOS password). Alternatives: run "
         "install.command on the LSM_AGENT volume in macOS, or enable lsm-guest-agent in "
         "macOS Settings > Privacy & Security > Accessibility.";
     else if(perm==1&&ax==1)
       guidance="Screen Recording and Accessibility are granted; rootless windows show live pixels and accept input.";
     else if(perm==1)
       guidance="Screen Recording is granted. If the mouse/keyboard does not work in rootless windows, Accessibility is not granted yet (older guest agent): use Repair guest integration below (one Recovery restart, no macOS password), run install.command on the LSM_AGENT volume, or enable lsm-guest-agent in Privacy & Security > Accessibility.";
     else if(provisioning=="needs_user")
       guidance="Automatic grant did not complete. In macOS Settings > Privacy & Security > Screen & System Audio Recording, enable lsm-guest-agent. LSM detects the grant automatically.";
     else
       guidance="LSM grants Screen Recording and Accessibility automatically during setup. For an imported macOS, use Repair guest integration below (one Recovery restart, no macOS password), run install.command on the LSM_AGENT volume, or enable lsm-guest-agent under Privacy & Security.";
     std::ostringstream o;o<<"{\"agent_connected\":"<<(bridge.is_connected()?"true":"false")
       <<",\"screen_recording\":\""<<(perm==1?"granted":perm==0?"denied":"unknown")<<"\""
       <<",\"accessibility\":\""<<(ax==1?"granted":ax==0?"denied":"unknown")<<"\""
       <<",\"post_event\":\""<<(post==1?"granted":post==0?"denied":"unknown")<<"\""
       <<",\"provisioning\":\""<<esc(provisioning)<<"\""
       <<",\"agent_name\":\"lsm-guest-agent\""
       <<",\"agent_version\":\""<<esc(bridge.agent_version())<<"\""
       <<",\"guidance\":\""<<esc(guidance)<<"\"}";
     return o.str();
   }
   if(path=="/api/vm/install/catalog"&&method=="GET")return vm_install_catalog_json();
   if(method=="POST"&&path=="/api/vm/install"){
     std::string err,vm_name;
     bool ok=start_vm_install(body,err,vm_name);
     std::fill(body.begin(),body.end(),'\0');body.clear();body.shrink_to_fit();
     if(!ok){code=400;return err_json(err);}
     return lsm::runtime::vm_install_json(vm_name);
   }
   if(path=="/api/vms"&&lsm::runtime::daemon_route_any_method(path)){
     // Shared with Windows (parity item 95); the
     // JSON bytes are unchanged.
     build_cfg();std::error_code ec;
     std::vector<lsm::runtime::VmListEntry> entries;
     fs::path vms=fs::path(root)/"runtime"/"reims-ctl"/"vms";
     for(auto& e:fs::directory_iterator(vms,ec)){
       if(!e.is_directory(ec))continue;
       std::string name=e.path().filename().string();if(!valid_vm_name(name))continue;
       std::string show=vm_show(name);bool running=show_running(show);
       bool headless=running&&show.find("running headless")!=std::string::npos;
       entries.push_back({name,name==cfg.name,running,headless});
     }
     return lsm::runtime::vm_list_json(cfg.name,entries);
   }
   if(path=="/api/vm/settings"&&method=="GET"){
     build_cfg();std::string name=lsm::runtime::vm_settings_query_name(query,cfg.name); // parity item 171
     return vm_settings_json(name,code);
   }
   if(path=="/api/vm/settings"&&method=="POST"){
     build_cfg();std::string name=lsm::runtime::vm_settings_query_name(query,cfg.name); // parity item 171
     if(!valid_vm_name(name)){code=400;return err_json("invalid VM name");}
     fs::path dir=vm_dir_for(name);if(!fs::is_directory(dir)){code=404;return err_json("VM not found: "+name);}
     auto kv=parse_kv(body);
     // Intel iGPU comfort preset (lsm/intel_igpu_preset.hpp),
     // same expansion as the Windows daemon: preset=intel-igpu
     // fills the tuned values for this host, explicit keys win,
     // then the normal validation/apply below run unchanged.
     if(kv.count("preset")){
       if(!lsm::runtime::intel_igpu_preset_value_valid(kv["preset"])){
         code=400;return err_json("preset must be intel-igpu");}
       long long host_ram_mib=0;
       {std::ifstream f("/proc/meminfo");std::string k,unit;long long kb=0;
        while(f>>k>>kb>>unit)if(k=="MemTotal:"){host_ram_mib=kb/1024;break;}}
       const auto preset=lsm::runtime::intel_igpu_preset(
         static_cast<long>(std::thread::hardware_concurrency()),host_ram_mib);
       auto fill=[&](const char* key,const std::string& value){
         if(!kv.count(key))kv[key]=value;};
       fill("cpus",std::to_string(preset.cpus));
       fill("memory_mib",std::to_string(preset.memory_mib));
       fill("guest_resolution",preset.guest_resolution);
       fill("guest_refresh_rate",preset.guest_refresh_rate);
       fill("guest_performance",preset.guest_performance);
       fill("cpu_pinning",preset.cpu_pinning?"on":"off");
       fill("rootless_scale",preset.rootless_scale);
     }
     std::string show=vm_show(name);bool running=show_running(show);
     if(kv.count("display_mode")){
       if(kv["display_mode"]!="window"&&kv["display_mode"]!="desktop"){code=400;return err_json("display mode must be window or desktop");}
       if(name==cfg.name){if(!set_display_mode(kv["display_mode"])){code=lsm::runtime::linux_settings_http_code(false);return lsm::runtime::linux_settings_error_json("display mode");}}
       else if(!save_vm_display_mode(name,kv["display_mode"])){code=500;return err_json("could not save VM display mode");}
     }
     if(kv.count("rootless_backend")){
       std::string backend=kv["rootless_backend"];
       if(!lsm::runtime::display_backend_valid(backend)){
         code=400;return err_json("rootless backend must be auto, x11 or wayland");
       }
       settings.rootless_backend=backend;bool persisted=save_settings();
       if(settings.display_mode=="window")ensure_compositor();
       if(!persisted){code=lsm::runtime::linux_settings_http_code(persisted);return lsm::runtime::linux_settings_error_json("VM");}
     }
     if(kv.count("rootless_scale")){
       std::string scale=kv["rootless_scale"];
       // Shared with Windows (parity item 166); the atof()
       // reading and this wording are unchanged.
       if(!lsm::runtime::vm_settings_rootless_scale_valid(scale)){code=400;return err_json("rootless scale must be auto or 0.5-3");}
       settings.rootless_scale=scale;bool persisted=save_settings();
       compositor.set_scale_pref(scale);compositor.refresh_windows();
       if(!persisted){code=lsm::runtime::linux_settings_http_code(persisted);return lsm::runtime::linux_settings_error_json("VM");}
     }
     if(kv.count("guest_performance")){
      std::string mode=kv["guest_performance"];
      if(mode!="off"&&mode!="balanced"&&mode!="performance"){
        code=400;return err_json("guest performance must be off, balanced or performance");
      }
      if(!save_vm_setting(name,"guest_performance",mode)){
        code=500;return err_json("could not save guest performance");}
      // Per-VM only; do not mirror into the global settings (that
      // mirror is what other VMs used to inherit).
      reconcile_bridge_vm();
      if(name==bridge_vm_name)send_guest_performance();
    }
    if(kv.count("cpu_pinning")){
      std::string v=kv["cpu_pinning"];
      if(v!="on"&&v!="off"){code=400;return err_json("cpu pinning must be on or off");}
      settings.cpu_pinning=(v=="on");bool persisted=save_settings();
      apply_cpu_pinning(true);
      if(!persisted){code=lsm::runtime::linux_settings_http_code(persisted);return lsm::runtime::linux_settings_error_json("VM");}
    }
    if(kv.count("guest_resolution")){
      // Guest resolution mode + framebuffer size in vm.toml
      // [display]. "auto" (default) follows the window; a fixed
      // size is the opening/headless framebuffer. 3840x2160 lets
      // macOS pick a HiDPI "looks like 1920x1080" mode, which is what
      // makes rootless capture truly sharp on a scaled host display;
      // at 1920x1080 the guest is 1x and WindowServer upscales.
      std::string res=kv["guest_resolution"];
      static const char* allowed[]={"1280x720","1600x900","1920x1080",
        "2560x1440","3200x1800","3840x2160"};
      bool ok=res=="auto";for(auto a:allowed)if(res==a)ok=true;
      if(!ok){code=400;return err_json("guest resolution must be auto or one of 1280x720, 1600x900, 1920x1080, 2560x1440, 3200x1800, 3840x2160");}
      // "auto": the guest follows the reims window's size (debounced
      // DISPLAY_CHANGED + move re-layout, LSM_AUTO_RESOLUTION=1 in
      // [extra_env], which reims-ctl passes to QEMU and build_cfg
      // reads for the direct path). The stored resolution stays as
      // the size the window opens at. A fixed size records
      // LSM_AUTO_RESOLUTION=0 and writes the resolution below.
      {
        std::string out;int rc=provisioner.reims(
          "set "+name+" --env LSM_AUTO_RESOLUTION="+(res=="auto"?"1":"0"),&out);
        if(rc!=0){code=409;return err_json("Could not save guest resolution mode: "+failure_detail(out,rc,"LSM runtime set"));}
        if(res=="auto"){/* initial size unchanged; nothing else to write */}
      }
      if(res!="auto"){
      fs::path toml_path=dir/"vm.toml";
      std::string toml=read_file(toml_path);
      if(toml.empty()){code=409;return err_json("vm.toml not found for "+name);}
      std::string backup=toml_path.string()+".bak-resolution-"+
        std::to_string(static_cast<long long>(std::time(nullptr)));
      {std::ofstream b(backup,std::ios::trunc);b<<toml;}
      std::string out;bool in_display=false,done=false;
      std::istringstream lines(toml);std::string line;
      while(std::getline(lines,line)){
        std::string t=line;
        if(t=="[display]")in_display=true;
        else if(!t.empty()&&t[0]=='[')in_display=false;
        if(in_display&&!done&&t.rfind("resolution",0)==0){
          line="resolution = \""+res+"\"";done=true;
        }
        out+=line+"\n";
      }
      if(!done)out+="\n[display]\nresolution = \""+res+"\"\n";
      fs::path tmp=toml_path;tmp+=".tmp-lsm";
      {std::ofstream f(tmp,std::ios::trunc);f<<out;if(!f){code=500;return err_json("could not write vm.toml");}}
      std::error_code ec;fs::rename(tmp,toml_path,ec);
      if(ec){code=500;return err_json("could not replace vm.toml");}
      }
    }
    if(kv.count("guest_refresh_rate")){
      // Guest display refresh rate in vm.toml [display] refresh_rate.
      // A rate above the 60 Hz host panel (reims-vgpu LSM patch lets
      // the set rate stand above the screen's) keeps WindowServer
      // work from quantizing rootless capture to ~30 fps: measured
      // presented rAF target (Wayland, density 1.0) 30-35 fps at
      // 60 Hz, 41-48 at 120 Hz, 46-50 at 240 Hz, so 240 is the
      // recommended setting. "auto" clears it back to the host
      // screen's rate.
      std::string rate=kv["guest_refresh_rate"];
      static const char* allowed[]={"auto","60","90","120","144","240"};
      bool ok=false;for(auto a:allowed)if(rate==a)ok=true;
      if(!ok){code=400;return err_json("guest refresh rate must be one of auto, 60, 90, 120, 144, 240");}
      std::string out;int rc=provisioner.reims("set "+name+" --refresh-rate "+rate,&out);
      if(rc!=0){code=409;return err_json("Could not save guest refresh rate: "+failure_detail(out,rc,"LSM runtime set"));}
    }
    if(kv.count("cpus")||kv.count("memory_mib")){
       std::string toml=read_file(dir/"vm.toml");
       auto toml_ll=[&](const std::string& k,long long fallback){
         long long v=fallback;return parse_ll(toml_value(toml,k),v)?v:fallback;
       };
       long long cpus=name==cfg.name?settings.cpus:toml_ll("cpus",settings.cpus);
       long long memory=name==cfg.name?settings.ram_mb:toml_ll("memory_mib",settings.ram_mb);
       if((kv.count("cpus")&&!parse_ll(kv["cpus"],cpus))||
          (kv.count("memory_mib")&&!parse_ll(kv["memory_mib"],memory))){
         code=400;return err_json("CPU and memory values must be integers");
       }
       if(cpus<1||cpus>64||memory<1024||memory>262144){code=400;return err_json("CPU or memory value is out of range");}
       std::string out;int rc=provisioner.reims("set "+name+" --cpus "+std::to_string(cpus)+" --memory "+std::to_string(memory)+"M",&out);
       if(rc!=0){code=409;return err_json("Could not save CPU/memory: "+failure_detail(out,rc,"LSM runtime set"));}
       if(name==cfg.name){settings.cpus=static_cast<uint32_t>(cpus);settings.ram_mb=static_cast<uint32_t>(memory);bool persisted=save_settings();build_cfg();
         if(!persisted){code=lsm::runtime::linux_settings_http_code(persisted);return lsm::runtime::linux_settings_error_json("VM");}}
     }
     if(kv.count("hdd_gib")){
       if(running){code=409;return err_json("Stop the VM before changing virtual HDD capacity.");}
       long long gib_ll=0;
       if(!parse_ll(kv["hdd_gib"],gib_ll)||gib_ll<8||gib_ll>16384){code=400;return err_json("virtual HDD capacity must be between 8 and 16384 GiB");}
       uint64_t gib=static_cast<uint64_t>(gib_ll);
       lsm::runtime::DiskImageInfo disk;std::string err;
       if(!lsm::runtime::disk_inspect((dir/"disk.qcow2").string(),disk,err)){code=409;return err_json(err);}
       bool shrink=gib*(1ull<<30)<disk.virtual_bytes;
       if(shrink&&kv["confirm_shrink"]!="shrink"){code=409;return err_json("HDD shrink requires confirm_shrink=shrink");}
       std::string note;
       if(!lsm::runtime::disk_resize((dir/"disk.qcow2").string(),gib*(1ull<<30),shrink,note,err)){code=409;return err_json(err);}
       return lsm::runtime::vm_settings_hdd_note_json(note);
     }
     return vm_settings_json(name,code);
   }
   if(path=="/api/vm/sip"&&method=="GET"){
     build_cfg();std::string name=query_get(query,"name");if(name.empty())name=cfg.name;
     if(!valid_vm_name(name)){code=400;return err_json("invalid VM name");}
     if(!fs::is_directory(vm_dir_for(name))){code=404;return err_json("VM not found: "+name);}
     bool running=show_running(vm_show(name));
     return lsm::runtime::vm_sip_get_json(name,sip_status_json(name,running));
   }
   if(path=="/api/vm/sip"&&method=="POST"){
     build_cfg();std::string name=query_get(query,"name");if(name.empty())name=cfg.name;
     if(!valid_vm_name(name)){code=400;return err_json("invalid VM name");}
     fs::path dir=vm_dir_for(name);
     if(!fs::is_directory(dir)){code=404;return err_json("VM not found: "+name);}
     if(!fs::exists(dir/"opencore.qcow2")){code=409;return err_json("VM '"+name+"' has no opencore.qcow2; SIP settings cannot be changed.");}
     lsm::runtime::CsrOptions csr;std::string err;
     if(!lsm::runtime::parse_csr_options_json(body,csr,err)){code=400;return err_json(err);}
     std::string apply_when=json_string(body,"apply_when");
     if(apply_when.empty())apply_when="next_start";
     if(apply_when!="now"&&apply_when!="next_start"){code=400;return err_json("apply_when must be now or next_start");}
     bool running=show_running(vm_show(name));
     std::string oc=(dir/"opencore.qcow2").string();
     lsm::runtime::TemporaryCsrState st;
     if(running){
       if(apply_when=="now"){
         code=409;
         return lsm::runtime::vm_sip_needs_stop_json(name,false);
       }
       if(!lsm::runtime::queue_temporary_csr(root,name,oc,csr,st,err)){
         code=409;return err_json("Could not queue SIP settings for "+name+": "+err);
       }
       return lsm::runtime::vm_sip_queued_json(sip_status_json(name,true));
     }
     if(!lsm::runtime::apply_temporary_csr(root,name,oc,csr,st,err)){
       code=409;return err_json("Could not apply SIP settings to "+name+": "+err);
     }
     return lsm::runtime::vm_sip_applied_json(st.backup_path,sip_status_json(name,false));
   }
   if(path=="/api/vm/sip/restore"&&method=="POST"){
     build_cfg();std::string name=query_get(query,"name");if(name.empty())name=cfg.name;
     if(!valid_vm_name(name)){code=400;return err_json("invalid VM name");}
     fs::path dir=vm_dir_for(name);
     if(!fs::is_directory(dir)){code=404;return err_json("VM not found: "+name);}
     std::string apply_when=json_string(body,"apply_when");
     if(apply_when.empty())apply_when="next_start";
     bool running=show_running(vm_show(name));
     std::string oc=(dir/"opencore.qcow2").string();
     std::string err;
     if(running){
       if(apply_when=="now"){
         code=409;
         return lsm::runtime::vm_sip_needs_stop_json(name,true);
       }
       lsm::runtime::TemporaryCsrState st;
       if(!lsm::runtime::queue_csr_restore(root,name,oc,st,err)){
         code=409;return err_json("Could not queue SIP restore for "+name+": "+err);
       }
       return lsm::runtime::vm_sip_queued_json(sip_status_json(name,true));
     }
     bool restored=false;
     lsm::runtime::TemporaryCsrState st;
     if(lsm::runtime::load_temporary_csr_state(root,name,st)){
       if(!lsm::runtime::restore_recorded_csr(root,name,err,restored)){
         code=409;return err_json("Could not restore SIP settings for "+name+": "+err);
       }
     }else{
       // No recorded originals: restore SIP fully on from the newest
       // backup's values when one exists, else just csr=0.
       uint32_t target_csr=0;std::string target_boot;bool have_target=false;
       std::error_code ec;std::string newest;fs::file_time_type newest_time{};
       for(auto& e:fs::directory_iterator(dir,ec)){
         std::string fn=e.path().filename().string();
         if(fn.rfind("opencore.qcow2.bak",0)!=0)continue;
         auto t=e.last_write_time(ec);if(ec)continue;
         if(newest.empty()||t>newest_time){newest=e.path().string();newest_time=t;}
       }
       if(!newest.empty()){
         bool present=false;
         if(lsm::runtime::opencore_read_csr_qcow2(newest,target_csr,present,err)&&
            lsm::runtime::opencore_read_boot_args_qcow2(newest,target_boot,present,err))
           have_target=true;
       }
       lsm::runtime::CsrOptions csr;
       csr.profile=csr_profile_for(target_csr);csr.value=target_csr;
       csr.temporary=false;csr.boot_args=target_boot;
       csr.boot_args_set=have_target;csr.boot_args_confirmed=true;
       if(!lsm::runtime::apply_temporary_csr(root,name,oc,csr,st,err)){
         code=409;return err_json("Could not restore SIP settings for "+name+": "+err);
       }
       lsm::runtime::clear_temporary_csr_state(root,name);
       restored=true;
     }
     return lsm::runtime::vm_sip_restored_json(restored,sip_status_json(name,false));
   }
   if(method=="POST"&&path=="/api/vm/action"){
     build_cfg();std::string name=query_get(query,"name");if(name.empty())name=cfg.name;
     auto kv=parse_kv(body);std::string action=kv["action"];
     // Shared with Windows (parity item 139);
     // the gate order and bytes are unchanged,
     // and existence is still not checked.
     const auto gate=lsm::runtime::vm_action_gate(valid_vm_name(name),action);
     if(!gate.proceed){code=gate.code;return err_json(gate.error);}
     std::string show=vm_show(name);bool running=show_running(show);
     bool headless=running&&show.find("running headless")!=std::string::npos;
     std::string out;int rc=0;
     // Shared with Windows (parity item 178); the
     // condition and bytes are unchanged.
     if(lsm::runtime::vm_action_applies_queued_sip(running,action)){
       std::string sip_err;
       if(!apply_pending_sip(name,sip_err)){
         code=409;return err_json(lsm::runtime::vm_action_queued_sip_error(name,sip_err));
       }
     }
     if(action=="start"){
       if(running){
         if(name==cfg.name&&settings.display_mode=="window")
           hide_desktop_window_soon();
         else if(name!=cfg.name&&
                 vm_display_mode(name,false,false)=="window")
           hide_desktop_window_soon(name);
         return ok_json(true,",\"action\":\"already_running\"");
       }
       rc=provisioner.reims("start "+name,&out);
     }else if(action=="desktop"){
       if(name==cfg.name){
         // Reuse the Mac Apps desktop-open semantics for the current VM.
         body=lsm::runtime::desktop_open_restart_kv_requested(kv["restart_if_headless"])?"{\"restart_if_headless\":true}":"{}";
         return handle("POST","/api/desktop/open","",body,code,type);
       }
       if(running&&!headless){
         // Explicit desktop action for another VM: activation is
         // allowed here, for that VM's window only.
         bool raised=desktop_window_set_visible(true,true,name);
         return ok_json(true,std::string(",\"action\":\"already_open\",\"raised\":")+(raised?"true":"false"));
       }
       if(running&&headless){
         if(!lsm::runtime::desktop_open_restart_kv_requested(kv["restart_if_headless"])){code=409;return "{\"ok\":false,\"needs_restart\":true,\"error\":\"VM is running headless; restart it to open the desktop.\"}";}
         rc=provisioner.reims("stop "+name,&out);
         if(rc==0&&!wait_vm_stopped(name)){code=409;return err_json("VM did not stop in time; desktop was not opened.");}
         if(rc==0)rc=provisioner.reims("start "+name,&out);
       }else rc=provisioner.reims("start "+name,&out);
     }else if(action=="stop"){
       if(!running)return ok_json(true,",\"action\":\"already_stopped\"");
       if(name==cfg.name){
         // Shared with Windows (parity item 207); the
         // bare stop text is unchanged.
         if(!stop_current_vm(100)){code=409;return err_json(lsm::runtime::vm_action_current_stop_error(action,name,""));}
         return ok_json(true,",\"action\":\"stop\"");
       }
       rc=provisioner.reims("stop "+name,&out);
     }else if(action=="restart"){
       if(running){rc=provisioner.reims("stop "+name,&out);}
       // Shared with Windows (parity item 196); the
       // wait, condition and bytes are unchanged.
       if(lsm::runtime::vm_action_restart_stop_timeout(rc==0,running,rc!=0||!running||wait_vm_stopped(name,lsm::runtime::kVmActionRestartStopWaitSeconds))){code=409;return err_json(lsm::runtime::kVmActionRestartStopTimeoutError);}
       if(rc==0)rc=provisioner.reims("start "+name,&out);
     }else{code=400;return err_json("action must be start, stop, restart, or desktop");} // unreachable: vm_action_gate decided above
     if(rc!=0){code=409;return err_json(lsm::runtime::vm_action_failure_error(action,name,failure_detail(out,rc,"LSM runtime "+action)));}
     if(name==cfg.name){
       if(action=="stop")compositor.clear_windows();
       else {
         compositor.clear_windows();ensure_hostfwds(20);
         if(settings.display_mode=="window"){
           desktop_window_set_visible(false);
           hide_desktop_window_soon();ensure_compositor();
         }else{
           compositor.set_windows_visible(false);
           desktop_window_set_visible(true);
         }
         send_rootless_visible();
       }
     }else if(action=="desktop"){
       activate_desktop_explicit(name);
     }else if((action=="start"||action=="restart")&&
              vm_display_mode(name,false,false)=="window"){
       hide_desktop_window_soon(name);
     }
     return ok_json(true,",\"action\":\""+esc(action)+"\"");
   }

   if(method=="GET"&&path=="/api/vm/export-info"){
     build_cfg();std::string name=query_get(query,"name");if(name.empty())name=cfg.name;
     std::string dest=query_get(query,"dest");
     bool include_runtime=query_get(query,"include_runtime")!="0";
     lsm::runtime::VmExportInfo info;std::string err;
     if(!lsm::runtime::vm_export_inspect(root,name,dest,include_runtime,info,err)){
       code=409;return err_json(err);
     }
     // Shared with Windows (parity item 118); bytes unchanged.
     return lsm::runtime::vm_export_info_json(info.name,info.source_dir,info.dest_dir,info.required_bytes,info.free_bytes,info.include_runtime,info.running||show_running(vm_show(name)),info.warnings);
   }
   if(method=="POST"&&path=="/api/vm/export"){
     build_cfg();std::string name=query_get(query,"name");if(name.empty())name=cfg.name;
     std::string dest=json_string(body,"dest");
     bool include_runtime=json_bool(body,"include_runtime",true);
     {std::lock_guard<std::mutex> lk(export_job.mu);
      if(export_job.running){code=409;return err_json("An export is already running.");}}
     lsm::runtime::VmExportInfo info;std::string err;
     if(!lsm::runtime::vm_export_inspect(root,name,dest,include_runtime,info,err)){
       code=409;return err_json(err);
     }
     if(info.running||show_running(vm_show(name))){
       code=409;return err_json("VM '"+name+"' is running; stop it before exporting so the disk copy is consistent.");
     }
     if(export_thread.joinable())export_thread.join();
     {
       std::lock_guard<std::mutex> lk(export_job.mu);
       export_job.active=true;export_job.running=true;export_job.failed=false;
       export_job.ready=false;export_job.error.clear();export_job.vm_name=name;
       export_job.dest_dir=info.dest_dir;export_job.title="Exporting VM";
       export_job.detail="Copying '"+name+"' to "+info.dest_dir;
       export_job.started=static_cast<int64_t>(std::time(nullptr));
     }
     export_thread=std::thread([this,name,dest,include_runtime]{
       lsm::runtime::VmExportOptions opt;opt.include_runtime=include_runtime;
       lsm::runtime::VmExportResult res;std::string err;
       bool ok=lsm::runtime::vm_export_copy(root,name,dest,opt,
         [this](const std::string& line){
           std::lock_guard<std::mutex> lk(export_job.mu);
           export_job.detail=line;
         },res,err);
       std::lock_guard<std::mutex> lk(export_job.mu);
       export_job.running=false;export_job.ready=ok;export_job.failed=!ok;
       export_job.title=ok?"Export complete":"Export failed";
       export_job.detail=ok?("Exported to "+res.dest_dir+
         ". Import it later with LSM VM folder import."):err;
       export_job.error=ok?"":err;
       if(ok)export_job.dest_dir=res.dest_dir;
     });
     return lsm::runtime::vm_export_started_json(info.dest_dir,info.required_bytes,info.free_bytes);
   }
   if(method=="GET"&&path=="/api/vm/export/progress"){
     std::lock_guard<std::mutex> lk(export_job.mu);
     return lsm::runtime::vm_export_progress_json(export_job.active,export_job.running,export_job.ready,export_job.failed,export_job.vm_name,export_job.dest_dir,export_job.title,export_job.detail,export_job.error,export_job.started?std::max<int64_t>(0,static_cast<int64_t>(std::time(nullptr))-export_job.started):0);
   }
   if(method=="GET"&&path=="/api/vm/delete-info"){
     build_cfg();std::string name=query_get(query,"name");if(name.empty())name=cfg.name;
     lsm::runtime::VmDeleteInfo info;std::string err;
     if(!lsm::runtime::vm_delete_inspect(root,name,info,err)){
       code=err.rfind("VM not found",0)==0?404:409;return err_json(err);
     }
     return lsm::runtime::vm_delete_info_json(info.name,info.path,info.total_bytes,info.running||show_running(vm_show(name)),name==cfg.name,info.warnings);
   }
   if(method=="POST"&&path=="/api/vm/delete"){
     build_cfg();std::string name=query_get(query,"name");if(name.empty())name=cfg.name;
     auto kv=parse_kv(body);
     return delete_vm(name,kv["confirm_name"],
                      kv["stop_if_running"]=="true",code);
   }
   if(method=="POST"&&path=="/api/vm/agent-iso"){
     build_cfg();std::string name=query_get(query,"name");if(name.empty())name=cfg.name;
     if(!valid_vm_name(name)){code=400;return err_json("invalid VM name");}
     auto kv=parse_kv(body);std::string action=kv["action"];
     if(action!="build"&&action!="mount"&&action!="unmount"&&action!="status"){code=400;return err_json("action must be build, mount, unmount, or status");}
     if(lsm::runtime::agent_iso_daemon_repairs_runtime_assets(action)){
      std::string repair_error;
      provisioner.set_root(root);provisioner.set_vm_name(name);
      if(!provisioner.ensure_runtime(repair_error)){code=lsm::runtime::kAgentIsoDaemonRepairFailureHttpCode;return err_json(repair_error);}}
     fs::path script=exe_dir()/".."/"share"/"lsm"/"agent-iso.sh";
     if(!fs::exists(script))script=fs::path(root)/"share"/"lsm"/"agent-iso.sh";
     if(!fs::exists(script))script=fs::path(lsm::core::linux_home_dir())/".local/share/lsm/agent-iso.sh";
     if(!fs::exists(script)){code=409;return err_json("agent-iso.sh is not installed");}
     std::string out;
     int rc=run_argv({"/bin/sh","-c","LSM_ROOT=\"$1\" LSM_VM_NAME=\"$2\" sh \"$3\" \"$4\"","lsm-agent-iso",root,name,script.string(),action},&out);
     if(rc!=0){code=409;return err_json("Agent ISO "+action+" failed for "+name+": "+failure_detail(out,rc,"agent-iso.sh "+action));}
     return lsm::runtime::agent_iso_answer_json(action,out,"LSM_GUEST_SSH_TARGET");
   }
   if(method=="POST"&&path=="/api/vm/select"){
     build_cfg();std::string name=query_get(query,"name");
     if(name.empty())name=json_string(body,"name");
     if(name.empty()){auto kv=parse_kv(body);name=kv["name"];}
     std::string err;
     if(!select_vm(name,err)){code=400;return err_json(err);}
     build_cfg();
     return lsm::runtime::vm_select_current_json(cfg.name);
   }
   if(path=="/api/vm/status"&&lsm::runtime::daemon_route_any_method(path)){
     build_cfg();
     std::string name=query_get(query,"name");
     if(name.empty())name=query_get(query,"vm");
     if(name.empty())name=cfg.name;
     if(!valid_vm_name(name)){code=400;return err_json("invalid VM name");}
     bool current=name==cfg.name;
     // A stale bridge_vm_name (previous VM stopped, this one
     // running with its agent connected) made a running guest
     // report "booting" forever -- Manager stuck on
     // "Waking up..." with 67 apps listed (2026-12-22). Adopt the
     // connected agent for the running current VM before judging
     // readiness.
     reconcile_bridge_vm();
     auto st=vm.status(bridge_for(name));
     std::string state="stopped";
     long long pid=current?st.pid:0;
     bool qmp=false;
     long long cpus=settings.cpus,memory=settings.ram_mb;
     fs::path dir=vm_dir_for(name);
     std::string toml=read_file(dir/"vm.toml");
     long long parsed=0;
     if(parse_ll(toml_value(toml,"cpus"),parsed))cpus=parsed;
     if(parse_ll(toml_value(toml,"memory_mib"),parsed))memory=parsed;
     bool installed=vm_installed(name);
     bool running=fs::is_directory(dir)&&show_running(vm_show(name));
     // Shared JSON/state decision with the Windows daemon
     // (byte-identical here, parity item 94).
     state=lsm::runtime::vm_status_state(installed,running,bridge_for(name));
     if(running){
       pid=vm_qemu_pid(name);
       if(current){
         std::string resp;
         qmp=vm.send_qmp_command("{\"execute\":\"query-status\"}",resp);
       }
     }
     lsm::runtime::VmStatus vs;
     vs.state=state;vs.vm_name=name;vs.current=current;
     vs.installed=installed;vs.pid=pid;
     vs.exit_code=current?st.last_exit_code:0;
     vs.uptime_ms=current?st.uptime_ms:0;
     vs.qmp_reachable=qmp;
     vs.guest_connected=bridge_for(name);
     vs.open_windows=bridge_for(name)?compositor.list_windows().size():0;
     vs.last_error=current?st.last_error:"";
     vs.qemu_log_tail=current?vm.read_qemu_log_tail(25):"";
     vs.vcpus=cpus;vs.ram_mb=memory;
     return lsm::runtime::vm_status_json(vs);
   }
   if(path=="/api/vm/log"&&lsm::runtime::daemon_route_any_method(path)){type=lsm::runtime::kDaemonPlainTextContentType;return vm.read_qemu_log_tail(lsm::runtime::kDaemonVmLogTailLines);}
   if(path=="/api/vm/cmdline"&&lsm::runtime::daemon_route_any_method(path)){type=lsm::runtime::kDaemonPlainTextContentType;build_cfg();return vm.build_qemu_command(cfg);}
   if(method=="POST"&&path=="/api/desktop/open"){
     build_cfg();
     // Parity item 221: refuse before the
     // display_mode rewrite below, as always.
     if(lsm::runtime::desktop_open_refuses_not_installed(
            lsm::runtime::vm_disks_installed(
                fs::exists(cfg.system_disk),
                fs::exists(cfg.opencore_disk)))){
       code=409;return err_json(lsm::runtime::kDesktopOpenNotInstalledError);
     }
     // Parity item 252: the press stays
     // session-first, but a display_mode save
     // that did not persist is logged naming
     // the VM instead of silently reverting
     // at the next daemon start.
     {const std::string log=lsm::runtime::desktop_open_mode_persist_log(cfg.name,set_display_mode("desktop",true));
      if(!log.empty())daemon_log(log);}
     std::string show;int show_rc=provisioner.reims("show "+cfg.name,&show);
     if(show_rc!=0){code=409;return err_json("Could not open the macOS desktop for "+cfg.name+": "+failure_detail(show,show_rc,"LSM runtime show"));}
     bool running=show.find("state         running")!=std::string::npos||show.find("state running")!=std::string::npos;
     bool headless=running&&show.find("running headless")!=std::string::npos;
     auto start_desktop=[&](const std::string& action)->std::string{
       {std::string sip_err;
        if(!apply_pending_sip(cfg.name,sip_err)){
          code=409;return err_json("Queued SIP settings could not be applied before starting "+cfg.name+": "+sip_err);}}
       std::string ignored;provisioner.reims("set "+cfg.name+" --ssh-port "+std::to_string(cfg.ssh_forward_port),&ignored);
       std::string out;int rc=provisioner.reims("start "+cfg.name,&out);
       if(rc!=0){code=409;return err_json(lsm::runtime::desktop_open_start_error(cfg.name,failure_detail(out,rc,"LSM runtime start")));}
       compositor.clear_windows();
       ensure_hostfwds(20);
       // The press that started it may bring its window forward;
       // a plain start never does (focus rule).
       activate_desktop_explicit();
       return lsm::runtime::desktop_open_success_json(action);
     };
     if(!running)return start_desktop("started");
     wake_vm_best_effort();
     // Parity item 165: the restart confirmation
     // reading and the running-VM decision are
     // shared with Windows (Linux rule verbatim).
     const auto decision=lsm::runtime::desktop_open_running_decision(!headless,lsm::runtime::desktop_open_restart_requested(body));
     if(decision==lsm::runtime::DesktopOpenRunningDecision::AlreadyOpen){
       // Explicit macOS Desktop press: the one place activation
       // is allowed, matched to this VM's window by pid.
       bool raised=desktop_window_set_visible(true,true);
       return lsm::runtime::desktop_open_already_open_json(raised);
     }
     if(decision==lsm::runtime::DesktopOpenRunningDecision::NeedsRestart){
       code=409;
       return lsm::runtime::desktop_open_needs_restart_json();
     }
     std::string out;int rc=provisioner.reims("stop "+cfg.name,&out);
     if(rc!=0){code=409;return err_json(lsm::runtime::desktop_open_stop_error(cfg.name,failure_detail(out,rc,"LSM runtime stop")));}
     for(int i=0;i<100;++i){
       std::string s;provisioner.reims("show "+cfg.name,&s);
       if(s.find("state         running")==std::string::npos&&s.find("state running")==std::string::npos)break;
       std::this_thread::sleep_for(std::chrono::seconds(1));
       if(i==99){code=409;return err_json("macOS did not stop in time; the desktop was not opened.");}
     }
     return start_desktop("restarted");
   }
   if(method=="POST"&&path=="/api/vm/start"){
     build_cfg();
     if(!bridge.is_connected()||bridge_vm_name==cfg.name)bridge_vm_name=cfg.name;
     settings.display_mode=vm_display_mode(cfg.name,false,settings.display_mode=="window");
     if(settings.display_mode=="window")ensure_compositor();
     else compositor.set_windows_visible(false);
     {lsm::core::QmpUnixClient qmp(cfg.qmp_socket);std::string resp;
      if(qmp.execute("{\"execute\":\"cont\"}",resp,1500)){
        if(settings.display_mode=="window")hide_desktop_window_soon();
        add_hostfwds();
        return lsm::runtime::vm_power_success_json(",\"action\":\"already_running\"");
      }}
     // reims-ctl VM present: desktop mode opens the full macOS desktop
     // window; window mode starts headless and apps appear rootless via
     // the guest bridge/compositor.
     if(fs::exists(cfg.system_disk)&&fs::exists(cfg.opencore_disk)){
       {std::string sip_err;
        if(!apply_pending_sip(cfg.name,sip_err)){
          code=lsm::runtime::kVmPowerFailureHttpCode;return lsm::runtime::vm_power_error_json("Queued SIP settings could not be applied before starting "+cfg.name+": "+sip_err);}}
       std::string ignored;provisioner.reims("set "+cfg.name+" --ssh-port "+std::to_string(cfg.ssh_forward_port),&ignored);
       std::string out;std::string args="start "+cfg.name;
       int rc=provisioner.reims(args,&out);
       if(rc==0){
         compositor.clear_windows();
         if(settings.display_mode=="window")hide_desktop_window_soon();
         bool fwd=ensure_hostfwds(20);
         return lsm::runtime::vm_power_success_json(",\"display_mode\":\""+settings.display_mode
           +"\",\"agent_forward\":"+(fwd?"true":"false"));
       }
       code=lsm::runtime::kVmPowerFailureHttpCode;return lsm::runtime::vm_power_error_json("Could not start "+cfg.name+": "+failure_detail(out,rc,"LSM runtime start"));
     }
     std::string err;
     if(vm.start(cfg,err)){compositor.clear_windows();
       if(settings.display_mode=="window")hide_desktop_window_soon();
       ensure_hostfwds(20);return lsm::runtime::vm_power_success_json();}
     code=lsm::runtime::kVmPowerFailureHttpCode;return lsm::runtime::vm_power_error_json(err);
   }
   if(method=="POST"&&path=="/api/vm/sleep"){
     std::string resp;bool ok=vm.send_qmp_command("{\"execute\":\"stop\"}",resp);
     if(!ok){code=lsm::runtime::kVmPowerFailureHttpCode;return lsm::runtime::vm_power_error_json("",lsm::runtime::kVmSleepFailureError);}return lsm::runtime::vm_power_success_json();
   }
   if(method=="POST"&&path=="/api/vm/stop"){
     // The reims VM's QEMU is not a child of lsmd, so VmManager alone
     // cannot stop it (measured: ok=true while the VM ran on >90s).
     if(!stop_current_vm(100)){code=lsm::runtime::kVmPowerFailureHttpCode;return lsm::runtime::vm_power_error_json("",lsm::runtime::kVmStopFailureError);}return lsm::runtime::vm_power_success_json();
   }
   if(method=="POST"&&path=="/api/vm/compact"){
     // Shared gate (parity item 206): running
     // first, then missing qemu-img/disk, the
     // same 409s as before.
     const auto gate=lsm::runtime::vm_compact_gate(vm.status().pid!=0,has_cmd("qemu-img"),fs::exists(cfg.system_disk));
     if(!gate.proceed){code=gate.code;return err_json(gate.error);}
     fs::path disk=cfg.system_disk;fs::path tmp=disk.string()+".compact.tmp";fs::path backup=disk.string()+".pre-compact";
     std::string out;int rc=run_argv({"qemu-img","convert","-O","qcow2",disk.string(),tmp.string()},&out);
     if(rc!=0){std::error_code ec;fs::remove(tmp,ec);code=500;return err_json("qemu-img convert failed: "+out);}
     rc=run_argv({"qemu-img","check",tmp.string()},&out);
     if(rc!=0){std::error_code ec;fs::remove(tmp,ec);code=500;return err_json("compacted disk check failed: "+out);}
     std::error_code ec;fs::rename(disk,backup,ec);if(ec){code=500;return err_json("could not back up original disk");}
     fs::rename(tmp,disk,ec);if(ec){fs::rename(backup,disk,ec);code=500;return err_json("could not install compacted disk; original restored");}
     return ok_json(true,",\"backup\":\""+esc(backup.string())+"\"");
   }

   if(method=="GET"&&path=="/api/guest-session/status"){
     auto st=vm.status(lsm::runtime::guest_connected_answer(bridge.is_connected(),false));
     auto hs=lsm::runtime::guest_session_host_status(root,cfg.ssh_forward_port);
     return lsm::runtime::guest_session_status_json(hs,lsm::runtime::guest_connected_answer(bridge.is_connected(),false),st.pid,vm_state_name(st.state));
   }
   if(method=="POST"&&(path=="/api/guest-session/enable"||path=="/api/guest-session/disable")){
     // Deliberately no password/body handling here: enable/disable must run
     // interactively so sudo/account prompts stay inside macOS.
     code=409;
     return err_json(lsm::runtime::guest_session_api_refusal(
       path.find("enable")!=std::string::npos));
   }
   if(method=="POST"&&path=="/api/guest-session/verify"){
     std::string err;
     if(verify_guest_session(err))return ok_json(true,",\"session_ready\":true");
     code=409;return err_json(err);
   }
   if(lsm::runtime::window_list_endpoint(path)&&lsm::runtime::daemon_route_any_method(path)){  // parity item 133
     // Shared with Windows (parity item 92); the JSON
     // bytes and gating are unchanged.
     build_cfg();
     std::string name=query_get(query,"vm");
     if(name.empty())name=query_get(query,"name");
     if(name.empty())name=cfg.name;
     if(!lsm::runtime::window_list_shown(
            settings.display_mode,compositor.windows_visible(),
            bridge_for(name)))return "[]";
     std::vector<lsm::runtime::WindowListEntry> entries;
     for(auto&w:compositor.list_windows()){
       lsm::runtime::WindowListEntry e;
       e.window_id=w.window_id;e.pid=w.pid;e.title=w.title;
       e.x=w.x;e.y=w.y;e.width=w.width;e.height=w.height;
       e.visible=w.visible;e.focused=w.focused;
       e.frames_presented=w.frames_presented;e.monitor=w.monitor;
       e.host_scale=w.host_scale;e.zoom=w.zoom;
       e.minimized=w.minimized;e.frame_width=w.frame_width;
       e.frame_height=w.frame_height;entries.push_back(e);}
     return lsm::runtime::window_list_json(entries);
   }
   auto apps_vm=[&]{
     build_cfg();
     std::string name=query_get(query,"vm");
     if(name.empty())name=query_get(query,"name");
     if(name.empty())name=cfg.name;
     return name;
   };
   if(method=="GET"&&path=="/api/apps"){
     std::string name=apps_vm();
     if(!valid_vm_name(name)){code=400;return err_json("invalid VM name");}
     return apps_json(name);
   }
   if(method=="GET"&&path=="/api/apps/status"){
     std::string name=apps_vm();
     if(!valid_vm_name(name)){code=400;return err_json("invalid VM name");}
     return apps_status_json(name);
   }
   if(method=="GET"&&path=="/api/apps/icon"){
     // Shared with Windows (parity item 102); the
     // 400 bytes are unchanged.
     std::string name=apps_vm();
     if(!valid_vm_name(name)){code=400;return lsm::runtime::invalid_vm_name_json();}
     std::string png=icon_png(name,query_get(query,"id"));type="image/png";
     if(png.empty()){code=404;type="text/plain";return {};}return png;
   }
   if(method=="POST"&&lsm::runtime::app_install_endpoint(path)){
     // install/import/add-builtin are one job (parity
     // item 91; shared classification, bytes unchanged).
     std::string name=apps_vm();
     if(!valid_vm_name(name)){code=400;return err_json("invalid VM name");}
     // Shared with Windows (parity item 163);
     // the body is the path literally, as before.
     if(lsm::runtime::app_install_body_missing(body)){code=400;return err_json("path is required");}
     install_async(name,lsm::runtime::app_install_body_path(body),lsm::runtime::app_install_endpoint_builtin(path));
     std::lock_guard<std::mutex> lk(install.mu);
     return lsm::runtime::app_install_start_json(install.job,name);
   }
   if(path=="/api/apps/install/status"&&lsm::runtime::daemon_route_any_method(path))return install_status_json();
   if(method=="POST"&&path=="/api/apps/launch"){
     std::string name=apps_vm();
     // Shared with Windows (parity item 130); Linux
     // launches in the named VM, so the gate's served
     // input is true and the 400 bytes are unchanged.
     if(lsm::runtime::app_launch_vm_gate(valid_vm_name(name),true)
          ==lsm::runtime::AppLaunchVmGate::InvalidVmName){
       code=lsm::runtime::kAppLaunchInvalidVmHttpCode;
       return lsm::runtime::app_launch_invalid_vm_json();}
     std::string err,hint;
     if(launch_app(name,body,err,hint))
       return lsm::runtime::app_launch_success_json(name,hint);
     code=lsm::runtime::kAppLaunchStartFailureHttpCode;return err_json(err);
   }
   if(method=="POST"&&path=="/api/apps/sync-guest"){
     // Shared JSON/error text with the Windows daemon (byte-identical
     // here); the per-VM library and fresh-install SSH backfill are
     // shared too (parity item 68). No request body is read.
     std::string name=apps_vm();
     if(!valid_vm_name(name)){code=400;return lsm::runtime::apps_sync_error_json("invalid VM name");}
     int port=vm_ssh_port(name);
     std::string target,key;
     if(port<=0||!guest_ssh_for(name,target,key)){
       code=409;
       return lsm::runtime::apps_sync_error_json(
           lsm::runtime::apps_sync_not_connected_error(name));
     }
     int synced=0;std::string err;bool ok=false;
     {std::lock_guard<std::recursive_mutex> lk(mu);
      auto reg=apps_for(name);
      ok=lsm::runtime::sync_guest_apps(reg,port,target,key,synced,err);}
     if(!ok){code=409;return lsm::runtime::apps_sync_error_json(err);}
     return lsm::runtime::apps_sync_success_json(name,synced,apps_status_json(name));
   }
   if(method=="POST"&&path=="/api/apps/shortcut"){
     // Explicit per-app request from the launcher: the only route
     // that places a macOS app shortcut on the Linux desktop.
     std::string name=apps_vm();
     if(!valid_vm_name(name)){code=400;return lsm::runtime::apps_invalid_vm_name_json();}
     auto reg=apps_for(name);
     lsm::runtime::AppBundleInfo info;bool found=false;
     // Shared with Windows (parity item 140); the
     // body is the app id literally, as before.
     {std::lock_guard<std::recursive_mutex> lk(mu);reg.load();found=reg.find(lsm::runtime::apps_body_app_id(body),info);}
     if(!found){code=404;return lsm::runtime::apps_shortcut_not_registered_json(name);}
     // Parity item 275: an empty icon_path/cache is not
     // an icon; fall through to a usable cache or none.
     std::string icon=lsm::runtime::app_shortcut_icon_path(
       info.icon_path,
       (fs::path(reg.icon_cache_dir())/(info.id+".png")).string());
     std::string out;
     if(!lsm::runtime::create_app_desktop_shortcut(info.name,info.id,icon,out,name)){
       code=500;return lsm::runtime::apps_shortcut_create_failed_json();}
     return lsm::runtime::apps_shortcut_created_json(out,name);
   }
   if(method=="POST"&&path=="/api/apps/remove"){
     std::string name=apps_vm();
     if(!valid_vm_name(name)){code=400;return lsm::runtime::apps_invalid_vm_name_json();}
     bool ok=false;
     // Shared with Windows (parity item 140); the
     // body is the app id literally, as before.
     std::string app_id=lsm::runtime::apps_body_app_id(body);
     {std::lock_guard<std::recursive_mutex> lk(mu);auto reg=apps_for(name);reg.load();ok=reg.remove_app(app_id);}
     // Shared cleanup decision (parity item 220): the
     // shortcuts go only after a successful registry
     // removal, as before; a removed entry was found.
     if(lsm::runtime::apps_remove_cleanup(ok,ok,true,false,false).shortcuts)
       lsm::runtime::remove_app_shortcuts("",app_id,name);
     return lsm::runtime::apps_remove_json(ok,name);
   }
   if(method=="POST"&&path=="/api/dialog/pick-app"){
     std::string p=pick_path(false);
     if(p.empty())return lsm::runtime::picker_cancelled_json(lsm::runtime::kAppPickerCancelledErrorLinux);
     return lsm::runtime::pick_app_json(p);
   }
   if(path=="/api/settings/resources"&&lsm::runtime::daemon_route_read_fallback(path)){
     auto host=lsm::core::probe_host_system(root);
     if(method=="POST"){
       std::istringstream in(body);uint32_t cpus=0,ram=0;if(!(in>>cpus>>ram)||cpus<1||ram<1024){code=400;return err_json("expected '<cpus> <memory_mib>'");}
       settings.cpus=cpus;settings.ram_mb=ram;bool persisted=save_settings();build_cfg();
       {std::string o;provisioner.reims("set "+cfg.name+" --cpus "+std::to_string(cpus)+" --memory "+std::to_string(ram)+"M",&o);}
       if(!persisted){code=lsm::runtime::linux_settings_http_code(persisted);return lsm::runtime::linux_settings_error_json("resource");}
       return ok_json(true,std::string(",\"restart_needed\":")+(vm.status().pid?"true":"false"));
     }
     std::ostringstream o;o<<"{\"cpus\":"<<settings.cpus<<",\"memory_mib\":"<<settings.ram_mb
       <<",\"host_cpus\":"<<host.logical_cpus<<",\"host_mib\":"<<host.total_ram_bytes/1048576
       <<",\"max_cpus\":"<<host.logical_cpus<<",\"max_mib\":"<<host.total_ram_bytes/1048576<<"}";return o.str();
   }
   if(path=="/api/settings/display-mode"&&lsm::runtime::daemon_route_read_fallback(path)){
     if(method=="POST"){
       std::string mode=lsm::runtime::display_mode_from_body(body);
       if(!lsm::runtime::display_mode_valid(mode)){code=400;return err_json("display mode must be window or desktop");}
       bool persisted=set_display_mode(mode);
       if(!persisted){code=lsm::runtime::linux_settings_http_code(persisted);return lsm::runtime::linux_settings_error_json("display mode");}
       bool running=vm.status().pid!=0;
       return ok_json(true,",\"display_mode\":\""+mode+"\",\"rootless_visible\":"+(mode=="window"?"true":"false")+",\"applies\":\""+(running?"immediately-seamless":"immediately")+"\"");
     }
     return "{\"display_mode\":\""+settings.display_mode+"\",\"modes\":[\"window\",\"desktop\"]}";
   }
   if(path=="/api/settings/display-backend"&&lsm::runtime::daemon_route_read_fallback(path)){
     if(method=="POST"){
       std::string backend=lsm::runtime::display_backend_from_body(body);
       if(!lsm::runtime::display_backend_valid(backend)){
         code=400;return err_json("rootless backend must be auto, x11 or wayland");
       }
       settings.rootless_backend=backend;bool persisted=save_settings();
       bool ok=true;
       if(settings.display_mode=="window")ok=ensure_compositor();
       if(!persisted){code=lsm::runtime::linux_settings_http_code(persisted);return lsm::runtime::linux_settings_error_json("display backend");}
       return ok_json(ok,",\"rootless_backend\":\""+backend+
         "\",\"active\":\""+compositor.active_backend()+
         "\",\"note\":\""+esc(compositor.backend_note())+
         "\",\"applies\":\"immediately\"");
     }
     return "{\"rootless_backend\":\""+settings.rootless_backend+
       "\",\"active\":\""+compositor.active_backend()+
       "\",\"note\":\""+esc(compositor.backend_note())+
       "\",\"backends\":[\"auto\",\"x11\",\"wayland\"]}";
   }
   if(path=="/api/settings/display-scale"&&lsm::runtime::daemon_route_read_fallback(path)){
     if(method=="POST"){
       std::string scale=lsm::runtime::display_scale_from_body(body);
       if(!lsm::runtime::display_scale_valid(scale)){code=400;return err_json("rootless scale must be auto or 0.5-3");}
       settings.rootless_scale=scale;bool persisted=save_settings();
       compositor.set_scale_pref(scale);compositor.refresh_windows();
       if(!persisted){code=lsm::runtime::linux_settings_http_code(persisted);return lsm::runtime::linux_settings_error_json("display scale");}
       return ok_json(true,",\"rootless_scale\":\""+scale+
         "\",\"host_scale\":"+std::to_string(compositor.host_scale())+
         ",\"effective_scale\":"+std::to_string(compositor.effective_scale())+
         ",\"guest_density\":"+std::to_string(compositor.guest_density())+
         ",\"applies\":\"immediately\"");
     }
     return "{\"rootless_scale\":\""+settings.rootless_scale+
       "\",\"host_scale\":"+std::to_string(compositor.host_scale())+
       ",\"effective_scale\":"+std::to_string(compositor.effective_scale())+
       ",\"guest_density\":"+std::to_string(compositor.guest_density())+"}";
   }
   if(path=="/api/settings/ui-scale"&&lsm::runtime::daemon_route_read_fallback(path)){
     // Shared with Windows (parity item 101);
     // the empty-body-is-auto rule and JSON
     // bytes are unchanged.
     if(method=="POST"){settings.ui_scale=body.empty()?"auto":body;bool persisted=save_settings();
       float scale=1.0f;try{if(settings.ui_scale!="auto")scale=std::stof(settings.ui_scale)/100.0f;}catch(...){}
       compositor.set_ui_scale(scale);
       if(!persisted){code=lsm::runtime::linux_settings_http_code(persisted);return lsm::runtime::linux_settings_error_json("ui scale");}
       return lsm::runtime::ui_scale_success_json();}
     return lsm::runtime::ui_scale_setting_json(settings.ui_scale,100);
   }
   if(path=="/api/settings/idle-shutdown"&&lsm::runtime::daemon_route_read_fallback(path)){
     // Shared with Windows (parity item 100);
     // the body rule and JSON bytes are
     // unchanged.
     if(method=="POST"){settings.idle_shutdown=lsm::runtime::daemon_toggle_on(body);bool persisted=save_settings();
       if(!persisted){code=lsm::runtime::linux_settings_http_code(persisted);return lsm::runtime::linux_settings_error_json("idle shutdown");}
       return lsm::runtime::daemon_toggle_success_json();}
     auto host=lsm::core::probe_host_system(root);
     return lsm::runtime::daemon_toggle_enabled_json(settings.idle_shutdown,",\"host_mib\":"+std::to_string(host.total_ram_bytes/1048576));
   }
   if(path=="/api/settings/auto-start"&&lsm::runtime::daemon_route_read_fallback(path)){
     if(method=="POST"){
       bool on=lsm::runtime::daemon_toggle_on(body);settings.auto_start=on;bool persisted=save_settings();
       fs::path unit=fs::path(lsm::core::linux_xdg_dir("XDG_CONFIG_HOME",".config"))/"systemd"/"user"/"lsmd.service";
       std::error_code ec;fs::create_directories(unit.parent_path(),ec);
       std::ofstream f(unit,std::ios::trunc);
       f<<"[Unit]\nDescription=LSM Linux daemon\nAfter=graphical-session.target\n\n[Service]\nExecStart="<<(exe_dir()/(fs::exists(exe_dir()/"lsmd")?"lsmd":"lsmd")).string()
        <<"\nRestart=on-failure\nEnvironment=LSM_ROOT="<<root<<"\n\n[Install]\nWantedBy=default.target\n";f.close();
       if(has_cmd("systemctl"))run_argv({"systemctl","--user",on?"enable":"disable","lsmd.service"});
       if(!persisted){code=lsm::runtime::linux_settings_http_code(persisted);return lsm::runtime::linux_settings_error_json("startup");}
       return lsm::runtime::daemon_toggle_success_json();
     }
     return lsm::runtime::daemon_toggle_enabled_json(settings.auto_start);
   }
   if(path=="/api/update/status"&&lsm::runtime::daemon_route_any_method(path))return updater.state_json();
   if(method=="POST"&&path=="/api/update/check"){updater.check_async();return ok_json(true);}
   // Parity item 277: only a toggle verified persisted
   // (read back from update-auto.txt) earns {"ok":true};
   // an unpersisted one is a 500 carrying the error.
   if(method=="POST"&&path=="/api/update/auto"){bool persisted=updater.set_automatic(lsm::runtime::daemon_toggle_on(body));code=lsm::runtime::update_auto_toggle_http_code(persisted);return lsm::runtime::update_auto_toggle_answer_json(persisted);}
   if(method=="POST"&&path=="/api/update/install"){
     // Shared with Windows (parity item 194);
     // the refusal is decided before anything
     // is stopped and the 409 bytes are
     // unchanged.
     auto upd_state=updater.state();
     auto gate=lsm::runtime::update_install_gate(false,upd_state.available,upd_state.installing);
     std::string err=gate.error;
     if(gate.proceed)updater.install(err);
     code=409;return err_json(err);}
   if(path=="/api/share"&&lsm::runtime::daemon_route_read_fallback(path)){
     if(method=="POST"){bool on=body.find("on")!=std::string::npos;std::error_code ec;
       // Parity item 249: the share-off marker is the persisted
       // setting (present = off at the next daemon start, as the
       // startup read has it), so its state is read back after
       // the remove/write and only a verified marker earns the
       // {"ok":true,...} answer, like the Windows handler
       // (parity item 244); a toggle that did not persist is a
       // 500 carrying the error instead of a success the next
       // start silently reverses. The current session still
       // follows the request either way, so "off" stops sharing
       // now even when it cannot persist.
       auto marker=config_dir()/"share-off";
       if(on)fs::remove(marker,ec);else{fs::create_directories(config_dir(),ec);std::ofstream f(marker);f<<"off\n";f.close();}
       std::error_code vec;bool marker_present=fs::exists(marker,vec);
       bool persisted=lsm::runtime::share_toggle_persisted(on,marker_present,!vec);
       if(webdav)webdav->set_enabled(on);
       code=lsm::runtime::share_toggle_http_code(persisted);
       return lsm::runtime::share_toggle_answer_json(on,persisted);}
     // Shared with Windows (parity item 129);
     // the JSON bytes are unchanged.
     return lsm::runtime::share_status_json(webdav&&webdav->enabled(),"~/Linux",webdav?webdav->guest_url():"");
   }
   if(path=="/api/vm/shared-folders"||path=="/api/vm/shared-folders/add"||
      path=="/api/vm/shared-folders/remove"||
      path=="/api/vm/shared-folders/pick"){
     build_cfg();
     // Shared with the Windows daemon (single_vm there); the Linux
     // responses are byte-identical to the previous inline handler.
     lsm::runtime::SharedFoldersApiContext ctx;
     ctx.root=root;ctx.default_vm=cfg.name;
     ctx.vm_exists=[this](const std::string& n){
       return fs::is_directory(vm_dir_for(n));};
     ctx.running=[this](const std::string& n){
       return show_running(vm_show(n));};
     ctx.mounted=[this](const std::string& n){
       return shared_applied[n]==lsm::runtime::shared_folders_serialize(
           lsm::runtime::load_shared_folders(root,n));};
     ctx.pick_folder=[this]{return pick_path(true);};
     ctx.on_change=[this](const std::string& n,bool running){
       shared_applied.erase(n);
       refresh_webdav_shares(n);
       if(running)apply_shared_folders_async(n,true);};
     return lsm::runtime::shared_folders_api_response(
         ctx,method,path,query,body,code);
   }
   if(method=="POST"&&path=="/api/fs/open"){
     // Shared with Windows (parity item 224);
     // the synchronous decision and the
     // answer bytes are unchanged.
     fs::path shared=fs::path(root)/"fs";std::error_code ec;fs::create_directories(shared,ec);
     if(has_cmd("xdg-open")){spawn_detached({"xdg-open",shared.string()});
       return ok_json(lsm::runtime::fs_open_answer(lsm::runtime::FsOpenOutcome::Opened).code==200);}
     auto answer=lsm::runtime::fs_open_answer(lsm::runtime::FsOpenOutcome::OpenerUnavailable);
     code=answer.code;return err_json(answer.error);
   }
   if(method=="POST"&&path=="/api/diagnostics/export"){
     std::string out=diagnostics();return lsm::runtime::diagnostics_export_json(true,out);
   }
   // Shared with Windows (parity item 142);
   // "/api/usb/devices" reads with any method,
   // detach are POST-only, as before.
   {auto usb_action=lsm::runtime::usb_route_action(path,method);
    if(usb_action==lsm::runtime::UsbRouteAction::List)return usb_devices_json();
    if(usb_action==lsm::runtime::UsbRouteAction::Attach)return usb_attach(body,code);
    if(usb_action==lsm::runtime::UsbRouteAction::Detach)return usb_detach(body,code);}
   if(method=="POST"&&path=="/api/usb/grant-permission")return usb_grant_permission(code);
   if(method=="POST"&&path=="/api/compositor/test-window"){
     // Shared with Windows (parity item 132);
     // the 409/error and {"ok":true} bytes
     // are unchanged.
     std::string err;if(!compositor.is_running()&&!compositor.start({},err)){code=lsm::runtime::kCompositorTestFailureHttpCode;return lsm::runtime::compositor_test_error_json(err);}
     lsm::proto::WindowDescriptor d{};d.window_id=0x57534d;d.bounds={100,100,640,400};d.visible=1;
     if(!compositor.create_or_update_window(d,"LSM Linux test window")){code=lsm::runtime::kCompositorTestFailureHttpCode;return lsm::runtime::compositor_test_error_json("could not create X11 window");}
     std::vector<uint8_t> px(640*400*4);for(size_t i=0;i<px.size();i+=4){px[i]=0x40;px[i+1]=0x80;px[i+2]=0xff;px[i+3]=0xff;}
     compositor.present_bgra_frame(d.window_id,640,400,640*4,px.data());return lsm::runtime::compositor_test_success_json();
   }
   // Item 287: synchronous destroy; false means the test
   // window is already gone, so success is right here.
   if(method=="POST"&&path=="/api/compositor/close-test"){compositor.destroy_window(0x57534d);return lsm::runtime::compositor_test_success_json();}

   if(path=="/api/smbios/models"&&lsm::runtime::daemon_route_any_method(path))return lsm::runtime::smbios_models_json();
   if(path=="/api/smbios/generate"&&lsm::runtime::daemon_route_any_method(path)){
     std::string model=query_get(query,"model");if(model.empty())model="iMac20,1";
     std::string seed_s=query_get(query,"seed");
     lsm::runtime::SmbiosIdentity id;std::string err;
     uint64_t seed=0;try{seed=seed_s.empty()?0:std::stoull(seed_s);}catch(...){}
     if(!lsm::runtime::smbios_generate(model,seed,id,err)){code=400;return err_json(err);}
     return lsm::runtime::smbios_to_json(id);
   }
   if(path=="/api/smbios/show"&&lsm::runtime::daemon_route_any_method(path)){
     std::string cfg=query_get(query,"path");
     if(cfg.empty())cfg=lsm::core::resolve_vm_dir(root)+"/EFI/OC/config.plist";
     lsm::runtime::SmbiosIdentity id;std::string err;
     if(!lsm::runtime::smbios_read_config(cfg,id,err)){code=404;return err_json(err);}
     return lsm::runtime::smbios_to_json(id);
   }
   if(method=="POST"&&path=="/api/smbios/apply"){
     // Body: key=value lines: path, model, seed, product, serial, mlb, uuid, rom, board_product.
     auto kv=lsm::runtime::daemon_parse_kv_raw(body); // parity item 134
     // Shared with Windows (parity item 173);
     // presence semantics and bytes unchanged.
     std::string cfg=lsm::runtime::smbios_apply_target(kv,lsm::core::resolve_vm_dir(root)+"/EFI/OC/config.plist").path;
     // Shared with Windows (parity item 105);
     // presence semantics and bytes unchanged.
     lsm::runtime::SmbiosIdentity id;std::string err;
     if(!lsm::runtime::smbios_apply_identity(kv,id,err)){code=400;return err_json(err);}
     std::string backup;
     if(!lsm::runtime::smbios_apply_config(cfg,id,backup,err)){code=409;return err_json(err);}
     // Shared with Windows (parity item 164);
     // the non-ESP read-back result is
     // ignored and bytes are unchanged.
     lsm::runtime::SmbiosIdentity back;
     if(lsm::runtime::smbios_apply_read_back_answers_500(false,lsm::runtime::smbios_read_config(cfg,back,err))){code=500;return err_json(err);}
     return lsm::runtime::smbios_apply_success_json(backup,lsm::runtime::smbios_to_json(back));
   }

   if(path=="/api/smbios/esp-show"&&lsm::runtime::daemon_route_any_method(path)){
     std::string img=query_get(query,"path");
     std::string vm_name=query_get(query,"vm");
     if(!vm_name.empty()){
       if(!valid_vm_name(vm_name)){code=400;return err_json("invalid VM name");}
       img=(vm_dir_for(vm_name)/"opencore.qcow2").string();
     }
     if(img.empty())img=lsm::core::resolve_vm_dir(root)+"/opencore.qcow2";
     lsm::runtime::SmbiosIdentity id;std::string err;
     if(!lsm::runtime::smbios_read_opencore_qcow2(img,id,err)){code=409;return err_json(err);}
     return lsm::runtime::smbios_to_json(id);
   }
   if(method=="POST"&&path=="/api/smbios/esp-apply"){
     auto kv=lsm::runtime::daemon_parse_kv_raw(body); // parity item 134
     if(kv["confirm"]!="apply"){code=400;return err_json("confirm=apply is required; this changes the SMBIOS identity at next boot");}
     // Shared with Windows (parity item 137);
     // presence semantics and bytes unchanged.
     const auto esp_target=lsm::runtime::smbios_esp_apply_target(
         kv,lsm::core::resolve_vm_dir(root)+"/opencore.qcow2");
     if(esp_target.invalid_vm){code=400;return err_json("invalid VM name");}
     std::string img=esp_target.vm.empty()?esp_target.img
         :(vm_dir_for(esp_target.vm)/"opencore.qcow2").string();
     // Shared with Windows (parity item 105);
     // presence semantics and bytes unchanged.
     lsm::runtime::SmbiosIdentity id;std::string err;
     if(!lsm::runtime::smbios_apply_identity(kv,id,err)){code=400;return err_json(err);}
     std::string backup;
     bool allow=kv["allow_running_replace"]=="true";
     if(!lsm::runtime::smbios_apply_opencore_qcow2(img,id,backup,err,allow)){code=409;return err_json(err);}
     lsm::runtime::SmbiosIdentity back;
     // Shared with Windows (parity item 164);
     // the ESP read-back failure stays 500.
     if(lsm::runtime::smbios_apply_read_back_answers_500(true,lsm::runtime::smbios_read_opencore_qcow2(img,back,err))){code=500;return err_json(err);}
     return lsm::runtime::smbios_apply_success_json(backup,lsm::runtime::smbios_to_json(back));
   }
   if(lsm::runtime::runtime_command_endpoint(path)){  // /api/reims/* is a compat alias
     // Shared with Windows (parity item 114);
     // the endpoint spellings, arguments and
     // answer bytes are unchanged, and the
     // output is still rebranded to LSM.
     std::string sub=lsm::runtime::runtime_command_sub(path);
     std::string vm=query_get(query,"vm");if(vm.empty())vm=lsm::core::resolve_vm_name();
     std::string args=lsm::runtime::runtime_command_args(sub,vm);
     std::string out;int rc=provisioner.reims(args,&out);
     if(rc==127){code=409;return err_json(lsm::runtime::kRuntimeCommandNotInstalledErrorLinux);}
     return lsm::runtime::runtime_command_json(rc,rebrand_display(out));
   }

   if(path=="/api/disk/inspect"&&lsm::runtime::daemon_route_any_method(path)){
     lsm::runtime::DiskImageInfo info;std::string err;
     if(!lsm::runtime::disk_inspect(query_get(query,"path"),info,err)){code=404;return err_json(err);}
     return lsm::runtime::disk_info_json(info);
   }
   if(method=="POST"&&path=="/api/disk/import"){
     auto kv=lsm::runtime::daemon_parse_kv_raw(body); // parity item 134
     // Shared with Windows (parity item 138);
     // presence semantics unchanged.
     const auto import_target=lsm::runtime::disk_import_target(
         kv,lsm::core::resolve_vm_dir(root)+"/imported");
     const std::string& dest=import_target.dest;
     const std::string& name=import_target.name;
     auto mode=lsm::runtime::DiskImportMode::Auto;
     if(kv["mode"]=="system")mode=lsm::runtime::DiskImportMode::System;
     else if(kv["mode"]=="data")mode=lsm::runtime::DiskImportMode::Data;
     else if(kv["mode"]=="wrap-gpt")mode=lsm::runtime::DiskImportMode::WrapGpt;
     lsm::runtime::DiskImportResult res;std::string err;
     if(!lsm::runtime::disk_import(kv["path"],dest,name,mode,res,err)){code=409;return err_json(err);}
     std::string mark_err;bool marked=lsm::runtime::mark_imported_install(root,mark_err);
     // Automatic part: build (if stale) + mount the guest-agent ISO for the
     // next VM start. Installing inside macOS is NOT automatic: macOS never
     // auto-runs ISO content and the guest is not booted on this disk yet,
     // so the response names the two explicit routes instead of claiming
     // the agent was installed. An ISO failure does not undo the import.
     bool iso_attempted=false,iso_ok=false;std::string iso_out;
     if(res.mode_used!="data"&&kv["no_agent_iso"]!="1"){
       iso_attempted=true;
       build_cfg();
       fs::path script=exe_dir()/".."/"share"/"lsm"/"agent-iso.sh";
       if(!fs::exists(script))script=fs::path(root)/"share"/"lsm"/"agent-iso.sh";
       if(!fs::exists(script))script=fs::path(lsm::core::linux_home_dir())/".local/share/lsm/agent-iso.sh";
       if(!fs::exists(script))iso_out="agent-iso.sh is not installed";
       else{
         int rc=run_argv({"/bin/sh","-c","LSM_ROOT=\"$1\" LSM_VM_NAME=\"$2\" sh \"$3\" mount","lsm-agent-iso",root,cfg.name,script.string()},&iso_out);
         iso_ok=rc==0;
       }
     }
     return lsm::runtime::disk_import_answer_json(res.mode_used,res.output_path,res.wrapped_path,res.note,marked,iso_attempted,iso_ok,iso_out,lsm::runtime::disk_info_json(res.info),"LSM_GUEST_SSH_TARGET");
   }
   if(method=="POST"&&path=="/api/disk/resize"){
     auto kv=lsm::runtime::daemon_parse_kv_raw(body); // parity item 134
     uint64_t gib=std::strtoull(kv["size_gib"].c_str(),nullptr,10);
     std::string note,err;
     if(!lsm::runtime::disk_resize(kv["path"],gib*(1ull<<30),kv["allow_shrink"]=="1",note,err)){code=409;return err_json(err);}
     return lsm::runtime::disk_resize_answer_json(note);
   }
   if(method=="POST"&&path=="/api/stream/input-test"){
     // Unattended rootless input verification: synthesize through the
     // same compositor callback path as the Wayland/X11 seat handlers.
     auto geti=[&](const char* k)->long long{
       std::string pat=std::string("\"")+k+"\":";
       auto pos=body.find(pat);if(pos==std::string::npos)return 0;
       return std::strtoll(body.c_str()+pos+pat.size(),nullptr,10);};
     // Shared with Windows (parity item 136);
     // the action reading is unchanged.
     std::string action=
       lsm::runtime::stream_input_test_action(body);
     uint64_t wid=static_cast<uint64_t>(geti("window_id"));
     if(action=="text"){
       // Host-IME commit path without a physical IME: same InputText
       // frame the text-input-v3 commit handler sends.
       std::string text=json_string(body,"text");
       if(text.empty()){code=400;return err_json("text action needs a text field");}
       // Parity item 291: do not claim success for
       // a text frame that never reached the guest
       // (Windows answers 409 when not connected).
       if(!bridge.send_frame(lsm::proto::Channel::Window,lsm::proto::MsgType::InputText,
                         text.data(),static_cast<uint32_t>(text.size()))){
         code=409;return err_json("input-test failed: could not send text to guest");}
       return ok_json(true,",\"action\":\"text\"");
     }
     bool ok=compositor.inject_input_for_test(wid,action,
       static_cast<int>(geti("x")),static_cast<int>(geti("y")),
       static_cast<int>(geti("arg")));
     if(!ok){code=409;return err_json("input-test failed: unknown window or action '"+action+"'");}
     return ok_json(true,",\"action\":\""+esc(action)+"\"");
   }
   if(path=="/api/stream/status"&&lsm::runtime::daemon_route_any_method(path)){
     // Linux contract (parity item 93): the shared
     // stream-status answer; the Windows daemon
     // answers the same fields instead of its own
     // streamer shape.
     static uint64_t prev_presented=0;
     static double prev_at_secs=0;
     uint64_t presented=compositor.presented_total();
     double now_secs=std::chrono::duration<double>(
       std::chrono::steady_clock::now().time_since_epoch()).count();
     lsm::runtime::StreamStatus st;
     st.guest_connected=lsm::runtime::guest_connected_answer(bridge.is_connected(),false);
     st.compositor_running=compositor.is_running();
     st.display_mode=settings.display_mode;
     st.rootless_visible=compositor.windows_visible();
     st.rootless_backend=settings.rootless_backend;
     st.rootless_backend_active=compositor.active_backend();
     st.rootless_backend_note=compositor.backend_note();
     st.rootless_scale=settings.rootless_scale;
     st.host_scale=compositor.host_scale();
     st.effective_scale=compositor.effective_scale();
     st.guest_density=compositor.guest_density();
     st.agent_version=bridge.agent_version();
     st.display=std::getenv("DISPLAY")?std::getenv("DISPLAY"):"";
     st.wayland_display=std::getenv("WAYLAND_DISPLAY")?std::getenv("WAYLAND_DISPLAY"):"";
     st.presented_total=presented;
     st.present_rejected_total=compositor.present_rejected_total();
     st.presented_fps=lsm::runtime::stream_presented_fps(
       prev_presented,prev_at_secs,presented,now_secs);
     st.ime_active=compositor.ime_active();
     st.frames_received=bridge.frames_received();
     st.events_sent=bridge.events_sent();
     st.wl_buffer_busy_drops_total=compositor.wl_buffer_busy_drops_total();
     st.guest_stream_complete=bridge.guest_stream_complete();
     st.guest_win_complete=bridge.guest_win_complete();
     st.guest_coalesced=bridge.guest_coalesced();
     st.guest_frames_sent=bridge.guest_frames_sent();
     st.guest_dirty_rect_seen=bridge.guest_dirty_rect_seen();
     st.guest_dirty_rect_full=bridge.guest_dirty_rect_full();
     st.guest_dirty_rect_used=bridge.guest_dirty_rect_used();
     st.guest_dirty_rect_rows=bridge.guest_dirty_rect_rows();
     st.guest_dirty_rect_frame_rows=bridge.guest_dirty_rect_frame_rows();
     st.physical_input=stream_physical_input();
     st.monitors=stream_monitors();
     return lsm::runtime::stream_status_json(st);}
   // Shared with Windows (parity item 99); the
   // JSON bytes are unchanged.
   code=lsm::runtime::kDaemonUnknownRouteHttpCode;
   return lsm::runtime::daemon_unknown_route_json(method,path);
 }

 // QEMU vCPU thread pinning. Unpinned, the hot vCPUs (WindowServer
 // and friends) migrate across cores/NUMA nodes and rootless FPS
 // drops: measured on Arch (40 physical cores, 2 NUMA, 32 vCPUs,
 // 673x439 rAF target window, Wayland density 1.0) 46.1-47.8 fps
 // unpinned vs 48.9-49.3 pinned, scale 1.65 42.6 vs 45.6
 // (2026-12-08). Each vCPU thread gets its own host core; QEMU's
 // emulator/reims/IO threads share the reserved tail cores so they
 // do not steal cycles from a vCPU. Re-applied from the idle loop
 // because reims spawns new graphics threads while running.
 long long pinned_qemu_pid=0;
 std::set<long long> pinned_tids;
 void apply_cpu_pinning(bool force=false){
   build_cfg();
   fs::path dir=vm_dir_for(cfg.name);
   long long pid=0;
   {std::string t=read_file(dir/"qemu.pid");
    parse_ll(t.substr(0,t.find_first_of("\r\n")),pid);}
   if(pid<=0||::kill(static_cast<pid_t>(pid),0)!=0){
     pinned_qemu_pid=0;pinned_tids.clear();return;
   }
   // Only ever touch our QEMU: the pid file could be stale and the
   // pid reused by an unrelated process.
   std::string comm=read_file(fs::path("/proc")/std::to_string(pid)/"comm");
   if(comm.rfind("qemu",0)!=0){pinned_qemu_pid=0;pinned_tids.clear();return;}
   if(pid!=pinned_qemu_pid){pinned_qemu_pid=pid;pinned_tids.clear();force=true;}
   long host_cpus=sysconf(_SC_NPROCESSORS_ONLN);
   if(host_cpus<4)return;
   long reserve=std::min(8L,std::max(1L,host_cpus/5));
   long vcpu_cores=host_cpus-reserve;
   std::error_code ec;
   fs::path tasks=fs::path("/proc")/std::to_string(pid)/"task";
   for(auto& e:fs::directory_iterator(tasks,ec)){
     long long tid=0;
     if(!parse_ll(e.path().filename().string(),tid)||tid<=0)continue;
     if(!force&&pinned_tids.count(tid))continue;
     std::string tcomm=read_file(e.path()/"comm");
     while(!tcomm.empty()&&(tcomm.back()=='\n'||tcomm.back()=='\r'))tcomm.pop_back();
     cpu_set_t set;CPU_ZERO(&set);
     if(settings.cpu_pinning){
       long long vcpu=-1;
       if(tcomm.rfind("CPU ",0)==0){
         auto slash=tcomm.find('/');
         if(slash!=std::string::npos)
           parse_ll(tcomm.substr(4,slash-4),vcpu);
       }
       if(vcpu>=0)CPU_SET(static_cast<int>(vcpu%vcpu_cores),&set);
       else for(long c=vcpu_cores;c<host_cpus;++c)CPU_SET(static_cast<int>(c),&set);
     }else{
       for(long c=0;c<host_cpus;++c)CPU_SET(static_cast<int>(c),&set);
     }
     if(sched_setaffinity(static_cast<pid_t>(tid),sizeof(set),&set)==0)
       pinned_tids.insert(tid);
   }
 }
 void send_rootless_visible(){
   if(!bridge.is_connected())return;
   lsm::proto::RootlessVisibleEvent ev{};
   build_cfg();
   ev.visible=(settings.display_mode=="window"&&bridge_vm_name==cfg.name)?1u:0u;
   // Parity item 292: name a connected failure
   // once per episode instead of discarding it;
   // the idle tick re-sends, disconnected stays
   // the silent no-op above.
   bool sent=bridge.send_frame(lsm::proto::Channel::Window,
     lsm::proto::MsgType::SetRootlessVisible,&ev,sizeof(ev));
   if(sent){rootless_visible_send_warned.store(false);return;}
   std::string warning=lsm::runtime::rootless_visible_send_warning(
     sent,true,rootless_visible_send_warned.load(),ev.visible!=0);
   if(!warning.empty()){rootless_visible_send_warned.store(true);daemon_log(warning);}
 }
 // bridge_vm_name can go stale across VM switches: it is only set
 // at daemon start / VM start / app launch, so after Tahoe stops
 // and GoldenGate starts (agent reconnects), the tick kept sending
 // Tahoe's guest_performance=performance to the GoldenGate agent,
 // which overwrote its full-glass defaults with
 // reduceTransparency=1 every 30 s (measured 2026-12-22, even
 // after GoldenGate was set to off). If the bridge VM's QEMU is
 // gone but the current VM's is running and an agent is connected,
 // that agent is the current VM's: adopt it before sending
 // per-VM state.
 void reconcile_bridge_vm(){
   if(!bridge.is_connected())return;
   build_cfg();
   if(bridge_vm_name==cfg.name)return;
   if(!bridge_vm_name.empty()&&vm_qemu_pid(bridge_vm_name)>0)return;
   if(vm_qemu_pid(cfg.name)>0){
     daemon_log("bridge agent adopted for current VM: "+cfg.name+
                " (was "+(bridge_vm_name.empty()?"<none>":bridge_vm_name)+")");
     bridge_vm_name=cfg.name;
   }
 }
 void send_guest_performance(){
   if(!bridge.is_connected())return;
   reconcile_bridge_vm();
   lsm::proto::GuestPerformanceEvent ev{};
   std::string mode=vm_guest_performance(bridge_vm_name);
   ev.mode=mode=="performance"?2u:mode=="off"?0u:1u;
   // Parity item 292: as send_rootless_visible.
   bool sent=bridge.send_frame(lsm::proto::Channel::Window,
     lsm::proto::MsgType::SetGuestPerformance,&ev,sizeof(ev));
   if(sent){guest_performance_send_warned.store(false);return;}
   std::string warning=lsm::runtime::guest_performance_send_warning(
     sent,true,guest_performance_send_warned.load());
   if(!warning.empty()){guest_performance_send_warned.store(true);daemon_log(warning);}
 }
 double last_density_sent=0;
 void send_capture_density(bool force=false,bool force_full_frame=false){
   if(!bridge.is_connected()){last_density_sent=0;return;}
   double d=std::clamp(compositor.effective_scale(),1.0,2.0);
   // Fractional host scale (e.g. 1.65 on a 4K monitor): capturing at
   // exactly 1.65 makes WindowServer downscale the guest's 2x backing
   // store by a non-integer factor, which softens text visibly.
   // Oversample by ~9% and let the host compositor downscale to
   // the physical size: measured sharper at the same presented
   // FPS (Finder scroll 26.1 vs 26.3 fps at 1.65, 2026-12-08);
   // full 2x capture dropped the same test to 16.7 fps.
   if(d>=1.3)d=std::min(2.0,d*1.09); // ~1.8 at 1.65 host scale
   if(!force&&std::abs(d-last_density_sent)<0.01)return;
   lsm::proto::CaptureDensityEvent ev{};ev.density=static_cast<float>(d);
   ev.reserved=force_full_frame?1u:0u;
   // Parity item 292: record the density only
   // when the send landed (it was stored before
   // the send, so a failure read as applied),
   // and name a connected failure once per
   // episode; the idle tick re-sends.
   bool sent=bridge.send_frame(lsm::proto::Channel::Window,
     lsm::proto::MsgType::SetCaptureDensity,&ev,sizeof(ev));
   last_density_sent=lsm::runtime::capture_density_recorded(
     sent,d,last_density_sent);
   if(sent){capture_density_send_warned.store(false);return;}
   std::string warning=lsm::runtime::capture_density_send_warning(
     sent,true,capture_density_send_warned.load());
   if(!warning.empty()){capture_density_send_warned.store(true);daemon_log(warning);}
 }
 std::vector<lsm::runtime::StreamMonitor> stream_monitors(){
   std::vector<lsm::runtime::StreamMonitor> out;
   for(auto&m:compositor.monitors()){
     lsm::runtime::StreamMonitor e;
     e.name=m.name;e.x=m.x;e.y=m.y;e.width=m.width;
     e.height=m.height;e.scale=m.scale;e.dpi=m.dpi;
     e.primary=m.primary;out.push_back(e);
   }
   return out;
 }
 std::string monitors_json(){
   return lsm::runtime::stream_monitors_json(stream_monitors());
 }
 // Physical seat-input diagnostics: separates "the host compositor
 // never delivered the click/key" from "LSM consumed/dropped it" from
 // "it was forwarded to the guest" when input-test (synthetic, bypasses
 // the seat) works but a person's mouse/keyboard does not.
 lsm::runtime::StreamPhysicalInput stream_physical_input(){
   auto in=compositor.physical_input_stats();
   lsm::runtime::StreamPhysicalInput st;
   st.wl_pointer_enter=in.wl_pointer_enter;
   st.wl_pointer_leave=in.wl_pointer_leave;
   st.wl_pointer_motion=in.wl_pointer_motion;
   st.wl_pointer_button=in.wl_pointer_button;
   st.wl_pointer_axis=in.wl_pointer_axis;
   st.wl_keyboard_enter=in.wl_keyboard_enter;
   st.wl_keyboard_leave=in.wl_keyboard_leave;
   st.wl_keyboard_key=in.wl_keyboard_key;
   st.wl_keyboard_modifiers=in.wl_keyboard_modifiers;
   st.wl_seat_capabilities_events=in.wl_seat_capabilities_events;
   st.wl_seat_capabilities=in.wl_seat_capabilities;
   st.wl_pointer_bound=in.wl_pointer_bound;
   st.wl_keyboard_bound=in.wl_keyboard_bound;
   st.wl_button_forwarded=in.wl_button_forwarded;
   st.wl_button_consumed_traffic_light=in.wl_button_consumed_traffic_light;
   st.wl_button_consumed_move_resize=in.wl_button_consumed_move_resize;
   st.wl_button_dropped_no_window=in.wl_button_dropped_no_window;
   st.wl_button_release_swallowed=in.wl_button_release_swallowed;
   st.wl_key_forwarded=in.wl_key_forwarded;
   st.wl_key_dropped_no_window=in.wl_key_dropped_no_window;
   st.wl_key_dropped_preedit=in.wl_key_dropped_preedit;
   st.wl_key_dropped_unmapped=in.wl_key_dropped_unmapped;
   st.wl_key_release_swallowed=in.wl_key_release_swallowed;
   st.wl_text_commit_forwarded=in.wl_text_commit_forwarded;
   st.wl_leave_stale_ignored=in.wl_leave_stale_ignored;
   st.x11_button=in.x11_button;
   st.x11_key=in.x11_key;
   st.x11_motion=in.x11_motion;
   st.x11_focus_in=in.x11_focus_in;
   st.x11_focus_out=in.x11_focus_out;
   st.x11_button_forwarded=in.x11_button_forwarded;
   st.x11_key_forwarded=in.x11_key_forwarded;
   st.x11_button_consumed_traffic_light=in.x11_button_consumed_traffic_light;
   st.x11_button_release_swallowed=in.x11_button_release_swallowed;
   st.x11_key_dropped_unmapped=in.x11_key_dropped_unmapped;
   st.x11_text_commit_forwarded=in.x11_text_commit_forwarded;
   st.wl_pointer_window=in.wl_pointer_window;
   st.wl_keyboard_window=in.wl_keyboard_window;
   st.ime_preedit_active=in.ime_preedit_active;
   st.last_unix_ms=in.last_unix_ms;
   st.last_kind=in.last_kind;
   st.last_window_id=in.last_window_id;
   return st;
 }
 void idle_loop(){
   int tick=0;
   uint64_t prev_rejected=0,prev_presented=0;
   while(!g_stop){
     // Sleep in slices so SIGTERM is observed promptly instead of
     // after the full tick, and re-check between the steps below so
     // shutdown does not start another potentially blocking call.
     for(int i=0;i<20&&!g_stop;++i)
       std::this_thread::sleep_for(std::chrono::milliseconds(100));
     if(g_stop)break;
     std::lock_guard<std::recursive_mutex> state_lk(state_mu);
     // Force a resend every tick (2 s): a restarted guest agent
     // resets its capture density to 1.0, and a fast restart can
     // slip past the disconnect check, leaving frames at nominal
     // density (measured: 30 s of 1.0-density frames after an agent
     // update). The guest ignores an unchanged density, so the
     // resend is one tiny frame and never forces a full frame.
     // When presents are being rejected en masse (geometry race left
     // the host needing a full frame the guest will never send on
     // its own), request one within 2 s instead of freezing.
     uint64_t rejected=compositor.present_rejected_total();
     uint64_t presented=compositor.presented_total();
     bool reject_storm=rejected-prev_rejected>=10&&
       presented-prev_presented<(rejected-prev_rejected)/4;
     prev_rejected=rejected;prev_presented=presented;
     // Periodic resend only re-asserts the density (a restarted
     // agent resets to 1.0, so the value itself differs there);
     // only a reject storm asks the guest to clear its diff base
     // and send a full frame.
     send_capture_density(true,reject_storm);
     if(g_stop)break;
     if(++tick%5==0)csr_restore_tick();
     if(tick%3==1)usb_tick(); // attach selected USB devices (VM start / replug)
     if(g_stop)break;
     if(settings.display_mode=="window"&&!compositor.is_running())ensure_compositor();
     if(settings.display_mode!="window")compositor.set_windows_visible(false);
     send_rootless_visible(); // agent restart defaults to visible
     if(tick%15==3)ensure_no_focus_steal(); // KWin restart loses it
     if(tick%15==7)send_guest_performance(); // agent restart re-applies
     if(tick%15==11)shared_folders_tick(); // mount ~/Linux once guest SSH is up
     if(tick%15==13)dock_visibility_tick(); // Dock follows display mode
     apply_cpu_pinning(); // pin new QEMU/reims threads as they appear
     // Periodic re-assert is hide-only: in Desktop mode it must
     // never unminimize or activate over the user's work.
     if(tick%2==0)ensure_install_input_lock(install_job_running());
     if(tick%2==0&&settings.display_mode=="window"&&
        !install_job_running()&&vm_qemu_pid(cfg.name)>0)
       desktop_window_set_visible(false);
     if(g_stop)break;
     if(!compositor.list_windows().empty())last_window_seen=std::chrono::steady_clock::now();
     if(settings.idle_shutdown&&vm.status().pid&&compositor.list_windows().empty()&&
        std::chrono::steady_clock::now()-last_window_seen>std::chrono::minutes(10)){
       vm.stop_graceful(15000);last_window_seen=std::chrono::steady_clock::now();
     }
   }
 }
};
void serve_client(Daemon& d,int s){
 timeval tv{lsm::runtime::kDaemonHttpRecvTimeoutSeconds,0};setsockopt(s,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof(tv));
 std::string req;char buf[8192];size_t header_end=std::string::npos;
 while(req.size()<lsm::runtime::kDaemonHttpHeaderLimit&&(header_end=lsm::runtime::daemon_http_header_end(req))==std::string::npos){
   ssize_t n=::recv(s,buf,sizeof(buf),0);if(n<=0){::close(s);return;}req.append(buf,static_cast<size_t>(n));
 }
 if(header_end==std::string::npos){send_all(s,http_resp(lsm::runtime::kDaemonHttpHeadersTooLargeCode,lsm::runtime::daemon_http_headers_too_large_json()));::close(s);return;}
 auto head=lsm::runtime::daemon_http_parse_head(req.substr(0,header_end));
 std::string body=req.substr(header_end+4);
 while(body.size()<head.content_length){ssize_t n=::recv(s,buf,std::min(sizeof(buf),head.content_length-body.size()),0);if(n<=0)break;body.append(buf,static_cast<size_t>(n));}
 int code=200;std::string type;std::string resp=d.handle(head.method,head.path,head.query,body,code,type);
 send_all(s,http_resp(code,resp,type));::close(s);
}
} // namespace
int main(int argc,char** argv){
 std::signal(SIGINT,on_signal);std::signal(SIGTERM,on_signal);std::signal(SIGPIPE,SIG_IGN);
 // Shared with Windows (parity item 110); the --root/--port
 // scan, defaults and stoi narrowing are unchanged.
 const auto daemon_args=lsm::runtime::parse_daemon_args(argc,argv,lsm::core::resolve_lsm_root(),lsm::core::resolve_manager_port());
 std::string root=daemon_args.root;
 uint16_t port=daemon_args.port;
 std::error_code ec;fs::create_directories(root,ec);
 Daemon daemon(root);
 // Claim the manager port before starting any service. Starting
 // services first meant a second lsmd (e.g. an old deleted binary
 // that survived an update restart) grabbed the compositor, guest
 // bridge and WebDAV ports and kept holding QMP/agent state even
 // though its manager bind then failed (measured 2026-12-07: old and
 // new lsmd running side by side). On bind failure, exit without
 // having started anything.
 int fd=::socket(AF_INET,SOCK_STREAM|SOCK_CLOEXEC,0);if(fd<0){std::perror("socket");return 1;}
 int one=1;setsockopt(fd,SOL_SOCKET,SO_REUSEADDR,&one,sizeof(one));
 sockaddr_in addr{};addr.sin_family=AF_INET;addr.sin_port=htons(port);addr.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
 if(::bind(fd,reinterpret_cast<sockaddr*>(&addr),sizeof(addr))!=0||::listen(fd,64)!=0){
   std::perror("bind/listen manager port");::close(fd);return 1;
 }
 daemon.start_services();
 std::cout<<"[lsmd] Linux Subsystem for macOS daemon listening on http://127.0.0.1:"<<port<<" root="<<root<<" ui="<<daemon.ui_dir<<"\n"<<std::flush;
 std::thread idle([&]{daemon.idle_loop();});
 while(!g_stop){
   fd_set rf;FD_ZERO(&rf);FD_SET(fd,&rf);timeval tv{1,0};
   int r=::select(fd+1,&rf,nullptr,nullptr,&tv);if(r<=0)continue;
   int c=::accept(fd,nullptr,nullptr);if(c<0)continue;
   std::thread([&daemon,c]{serve_client(daemon,c);}).detach();
 }
 ::close(fd);
 // Bounded shutdown: the idle thread (or a service destructor) may
 // be parked in a blocking call that never observes g_stop, which
 // left main waiting in join forever after SIGTERM (2026-12-07).
 // Give the normal path a few seconds, then exit regardless; QEMU
 // guests are separate processes and keep running.
 std::thread([]{
   std::this_thread::sleep_for(std::chrono::seconds(5));
   std::cerr<<"[lsmd] shutdown timed out; exiting\n"<<std::flush;
   std::_Exit(0);
 }).detach();
 if(idle.joinable())idle.join();
 return 0;
}
