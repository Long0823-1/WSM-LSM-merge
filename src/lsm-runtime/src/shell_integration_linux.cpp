#include "lsm/shell_integration.hpp"
#include "lsm/app_icon_convert.hpp"
#include "lsm/paths.hpp"
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>
#include <set>
namespace lsm::runtime {
namespace fs=std::filesystem;
namespace {
std::string safe_name(std::string s){for(char&c:s)if(c=='/'||c=='\0'||c=='\n')c=' ';while(!s.empty()&&(s.back()==' '||s.back()=='.'))s.pop_back();return s.empty()?"Mac app":s;}
std::string slug(std::string s){for(char&c:s){if(!(std::isalnum((unsigned char)c)||c=='.'||c=='-'||c=='_'))c='-';}return s.empty()?"app":s;}
std::string desktop_escape(std::string s){std::string o;for(char c:s){if(c=='\n'||c=='\r')o+=' ';else o+=c;}return o;}
std::string exec_quote(const std::string& s){std::string o="\"";for(char c:s){if(c=='"'||c=='`'||c=='$'||c=='\\')o+='\\';o+=c;}return o+"\"";}
fs::path exe_dir(){char buf[4096]{};ssize_t n=::readlink("/proc/self/exe",buf,sizeof(buf)-1);if(n<=0)return fs::current_path();return fs::path(std::string(buf,static_cast<size_t>(n))).parent_path();}
std::string launcher_path(){
 fs::path p=exe_dir()/"lsmlaunch";if(fs::exists(p))return p.string();
 p=exe_dir()/"lsmlaunch";if(fs::exists(p))return p.string();
 p=exe_dir()/"lsm";if(fs::exists(p))return p.string()+" launch";
 p=exe_dir()/"lsm";if(fs::exists(p))return p.string()+" launch";
 return "lsmlaunch";
}
bool isolated_instance(){
 return (std::getenv("LSM_ROOT")||(std::getenv("LSM_ROOT")?std::getenv("LSM_ROOT"):std::getenv("WSM_ROOT")))||(std::getenv("LSM_VM_NAME")||(std::getenv("LSM_VM_NAME")?std::getenv("LSM_VM_NAME"):std::getenv("WSM_VM_NAME")))||(std::getenv("LSM_SSH_PORT")||(std::getenv("LSM_SSH_PORT")?std::getenv("LSM_SSH_PORT"):std::getenv("WSM_SSH_PORT")))||
        (std::getenv("LSM_AGENT_PORT")||(std::getenv("LSM_AGENT_PORT")?std::getenv("LSM_AGENT_PORT"):std::getenv("WSM_AGENT_PORT")))||(std::getenv("LSM_MANAGER_PORT")||(std::getenv("LSM_MANAGER_PORT")?std::getenv("LSM_MANAGER_PORT"):std::getenv("WSM_MANAGER_PORT")))||(std::getenv("LSM_WEBDAV_PORT")||(std::getenv("LSM_WEBDAV_PORT")?std::getenv("LSM_WEBDAV_PORT"):std::getenv("WSM_WEBDAV_PORT")));
}
std::string env_prefix(const std::string& vm_name=""){
 if(!isolated_instance()&&vm_name.empty())return {};
 std::string o="/usr/bin/env";
 auto add=[&](const char* name,const std::string& value){o+=" ";o+=name;o+="=";o+=exec_quote(value);};
 add("LSM_ROOT",core::resolve_lsm_root());
 add("LSM_VM_NAME",vm_name.empty()?core::resolve_vm_name():vm_name);
 add("LSM_SSH_PORT",std::to_string(core::resolve_ssh_port()));
 add("LSM_AGENT_PORT",std::to_string(core::resolve_agent_port()));
 add("LSM_MANAGER_PORT",std::to_string(core::resolve_manager_port()));
 add("LSM_WEBDAV_PORT",std::to_string(core::resolve_webdav_port()));
 if(const char* v=std::getenv("XDG_DATA_HOME");v&&*v)add("XDG_DATA_HOME",v);
 if(const char* v=std::getenv("XDG_CONFIG_HOME");v&&*v)add("XDG_CONFIG_HOME",v);
 if(const char* v=std::getenv("XDG_DESKTOP_DIR");v&&*v)add("XDG_DESKTOP_DIR",v);
 return o+" ";
}
std::string shortcut_file(const std::string& bundle_id,const std::string& vm_name=""){
 // Per-VM file: the same bundle id in two VMs gets two shortcuts,
 // each launching its own VM. Empty vm_name keeps the legacy name.
 if(vm_name.empty()&&!isolated_instance())return "lsm-"+slug(bundle_id)+".desktop";
 return "lsm-"+slug(vm_name.empty()?core::resolve_vm_name():vm_name)+"-"+slug(bundle_id)+".desktop";
}

bool write_desktop_preserving(const fs::path& file,const std::string& generated){
 std::error_code ec;fs::create_directories(file.parent_path(),ec);
 std::string existing;
 {std::ifstream in(file);existing.assign(std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>());}
 if(existing.empty()){
   // Parity item 256: close and read back; the pre-close
   // stream state called a failed flush a placed shortcut.
   std::ofstream f(file,std::ios::trunc);if(!f)return false;f<<generated;f.close();
   if(!f)return false;
   std::ifstream back(file);
   std::string landed((std::istreambuf_iterator<char>(back)),std::istreambuf_iterator<char>());
   return landed==generated;
 }
 // Reinstall/apps-sync updates generated fields but preserves user-added
 // keys, comments and localisations already in the shortcut.
 auto split_lines=[](const std::string& text){
   std::vector<std::string> lines;std::string line;
   for(char c:text){if(c=='\n'){lines.push_back(line);line.clear();}else if(c!='\r')line+=c;}
   if(!line.empty())lines.push_back(line);return lines;
 };
 auto key_of=[](const std::string& line){
   auto eq=line.find('=');return eq==std::string::npos?std::string{}:line.substr(0,eq);
 };
 auto gen_lines=split_lines(generated);
 std::set<std::string> generated_keys,seen;
 for(auto&line:gen_lines){auto k=key_of(line);if(!k.empty())generated_keys.insert(k);}
 std::string out;
 for(auto&line:split_lines(existing)){
   auto k=key_of(line);
   if(!k.empty()&&generated_keys.count(k)){
     if(seen.count(k))continue;
     seen.insert(k);
     for(auto&g:gen_lines)if(key_of(g)==k){out+=g+"\n";break;}
   }else out+=line+"\n";
 }
 for(auto&g:gen_lines){
   auto k=key_of(g);
   if(k.empty()||seen.count(k))continue;
   if(existing.find(g)==std::string::npos)out+=g+"\n";
 }
 fs::path tmp=file;tmp+=".tmp-lsm";
 {std::ofstream f(tmp,std::ios::trunc);if(!f)return false;f<<out;f.close();if(!f){fs::remove(tmp,ec);return false;}}
 fs::rename(tmp,file,ec);if(ec){fs::remove(tmp,ec);return false;}
 return true;
}
bool write_desktop(const fs::path& file,const std::string& name,const std::string& id,const std::string& icon,const std::string& vm_name=""){
 std::string launcher=launcher_path();
 std::string content="[Desktop Entry]\nType=Application\nVersion=1.0\nName="+desktop_escape(name)
  +"\nComment=macOS app via Linux Subsystem for macOS"+(vm_name.empty()?"":" ("+desktop_escape(vm_name)+")")
  +"\nExec="+env_prefix(vm_name)+launcher+" "+exec_quote(id)
  +"\nTerminal=false\nCategories=Utility;\nStartupWMClass=lsm-"+slug(id)+"\nX-LSM-Bundle-ID="+desktop_escape(id)+"\n"
  +(vm_name.empty()?"":"X-LSM-VM-Name="+desktop_escape(vm_name)+"\n");
 // Parity item 275: exists() alone wrote Icon= naming an
 // empty file; only a usable icon is named, else the
 // shortcut stays iconless as with no icon at all.
 if(app_icon_cache_usable(icon))content+="Icon="+icon+"\n";
 return write_desktop_preserving(file,content);
}
fs::path applications_dir(){return fs::path(core::linux_xdg_dir("XDG_DATA_HOME",".local/share"))/"applications";}
fs::path desktop_dir(){
 const char* xdg=std::getenv("XDG_DESKTOP_DIR");if(xdg&&*xdg)return xdg;
 return fs::path(core::linux_home_dir())/"Desktop";
}
}
bool convert_icns_to_ico(const std::string& icns_path,const std::string& out_path){
 // Parity item 201: the shared conversion is this
 // function's old logic verbatim (PNG input copied or
 // wrapped by output extension, .icns best PNG chunk);
 // Windows now runs the same code. Behaviour and output
 // bytes here are unchanged.
 return app_icon_convert_file(icns_path,out_path);
}
bool create_app_start_menu_shortcut(const std::string& app_name,const std::string& bundle_id,const std::string& icon_path,std::string& out_path,const std::string& vm_name){
 std::string file=shortcut_file(bundle_id,vm_name);
 fs::path app_file=applications_dir()/file;
 bool ok=write_desktop(app_file,app_name,bundle_id,icon_path,vm_name);
 // Also place on Desktop when that directory exists (do not create a Desktop folder unasked).
 std::error_code ec;
 // Parity item 256: the Desktop copy counts like the
 // Windows start-menu+Desktop pair; discarding it reported
 // linked over a missing Desktop shortcut.
 if(fs::is_directory(desktop_dir(),ec))
   ok=write_desktop(desktop_dir()/file,app_name,bundle_id,icon_path,vm_name)&&ok;
 out_path=app_file.string();return ok;
}
bool create_app_desktop_shortcut(const std::string& app_name,const std::string& bundle_id,const std::string& icon_path,std::string& out_path,const std::string& vm_name){
 // Only on explicit per-app request from the launcher/CLI. Desktop
 // folder only; existing files are updated preserving user keys.
 std::error_code ec;fs::create_directories(desktop_dir(),ec);
 fs::path file=desktop_dir()/shortcut_file(bundle_id,vm_name);
 bool ok=write_desktop(file,app_name,bundle_id,icon_path,vm_name);
 if(ok)::chmod(file.c_str(),0755);
 out_path=file.string();return ok;
}
void remove_app_shortcuts(const std::string&,const std::string& bundle_id,const std::string& vm_name,bool remove_legacy){
 std::error_code ec;
 std::string file=shortcut_file(bundle_id,vm_name);
 fs::remove(applications_dir()/file,ec);fs::remove(desktop_dir()/file,ec);
 if(!vm_name.empty()&&remove_legacy){
  // Pre-per-VM shortcut for the same app: it pointed at the old
  // single library, so it goes with this VM's entry.
  std::string legacy="lsm-"+slug(bundle_id)+".desktop";
  fs::remove(applications_dir()/legacy,ec);fs::remove(desktop_dir()/legacy,ec);
 }
}
int remove_generated_app_shortcuts(){
 int removed=0;std::error_code ec;
 for(auto dir:{applications_dir(),desktop_dir()}){
   if(!fs::is_directory(dir,ec))continue;
   for(auto&e:fs::directory_iterator(dir,ec)){
     if(e.path().extension()!=".desktop")continue;
     std::ifstream in(e.path());
     std::string content((std::istreambuf_iterator<char>(in)),
                         std::istreambuf_iterator<char>());
     if(content.find("X-LSM-Bundle-ID=")==std::string::npos)continue;
     // remove() unlinks a symlink itself, never its target.
     if(fs::remove(e.path(),ec))removed++;
   }
 }
 return removed;
}
bool register_windows_shell_associations(const std::string& lsm_exe_path,std::string& err){
 // Linux equivalent: XDG desktop entry + MIME defaults for dmg/pkg/app bundles.
 fs::path file=applications_dir()/"lsm-open.desktop";
 std::error_code ec;fs::create_directories(file.parent_path(),ec);
 std::string exe=lsm_exe_path.empty()?(exe_dir()/"lsm").string():lsm_exe_path;
 const std::string entry="[Desktop Entry]\nType=Application\nVersion=1.0\nName=LSM Mac App Installer\nExec="+exec_quote(exe)
  +" open %f\nTerminal=false\nCategories=Utility;\nMimeType=application/x-apple-diskimage;application/vnd.apple.installer+xml;application/x-macos-app;\nNoDisplay=true\n";
 {std::ofstream f(file,std::ios::trunc);if(!f){err="cannot write "+file.string();return false;}
  f<<entry;f.close();
  // Parity item 256: verify the entry landed before the
  // MIME defaults below point at it.
  std::ifstream back(file);
  std::string landed((std::istreambuf_iterator<char>(back)),std::istreambuf_iterator<char>());
  if(!f||landed!=entry){err="cannot write "+file.string();return false;}}
 fs::path mimeapps=fs::path(core::linux_xdg_dir("XDG_CONFIG_HOME",".config"))/"mimeapps.list";
 fs::create_directories(mimeapps.parent_path(),ec);
 std::string existing;{std::ifstream in(mimeapps);existing.assign(std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>());}
 auto ensure=[&](const std::string& mime){
   std::string line=mime+"=lsm-open.desktop";
   if(existing.find(line)==std::string::npos){
     if(existing.find("[Default Applications]")==std::string::npos)existing+="[Default Applications]\n";
     existing+=line+"\n";
   }
 };
 ensure("application/x-apple-diskimage");ensure("application/vnd.apple.installer+xml");ensure("application/x-macos-app");
 std::ofstream out(mimeapps,std::ios::trunc);if(!out){err="cannot write "+mimeapps.string();return false;}out<<existing;out.close();
 if(!out){err="cannot write "+mimeapps.string();return false;}
 std::ifstream back(mimeapps);
 std::string landed((std::istreambuf_iterator<char>(back)),std::istreambuf_iterator<char>());
 if(landed!=existing){err="cannot write "+mimeapps.string();return false;}
 return true;
}

namespace {
// The user's real desktop: XDG_DESKTOP_DIR when it names one, else
// ~/.config/user-dirs.dirs, else ~/Desktop. An isolated instance points
// XDG_DESKTOP_DIR inside its own root to keep Mac-app shortcuts separate;
// the Manager shortcut itself belongs on the real desktop, so that case
// falls through to user-dirs.
fs::path real_desktop_dir(){
 std::error_code ec;
 if(const char* xdg=std::getenv("XDG_DESKTOP_DIR");xdg&&*xdg){
   fs::path p=xdg;
   fs::path root=core::resolve_lsm_root();
   auto rel=p.lexically_relative(root);
   bool inside_root=!rel.empty()&&*rel.begin()!="..";
   if(!inside_root)return p;
 }
 fs::path cfg=fs::path(core::linux_xdg_dir("XDG_CONFIG_HOME",".config"))/"user-dirs.dirs";
 // user-dirs.dirs lives in the real config home even for isolated instances.
 if(const char* home=std::getenv("HOME");home&&*home)
   cfg=fs::path(home)/".config"/"user-dirs.dirs";
 std::ifstream in(cfg);std::string line;
 while(std::getline(in,line)){
   const std::string key="XDG_DESKTOP_DIR=";
   if(line.rfind(key,0)!=0)continue;
   std::string v=line.substr(key.size());
   if(v.size()>=2&&v.front()=='"'&&v.back()=='"')v=v.substr(1,v.size()-2);
   const std::string home_var="$HOME";
   if(v.rfind(home_var,0)==0)v=core::linux_home_dir()+v.substr(home_var.size());
   if(!v.empty()&&v.front()=='/')return v;
 }
 (void)ec;
 return fs::path(core::linux_home_dir())/"Desktop";
}
std::string manager_icon(){
 std::vector<fs::path> candidates={
   exe_dir()/".."/"share"/"lsm"/"manager"/"lsm.png",
   fs::path(core::linux_home_dir())/".local"/"share"/"icons"/"hicolor"/"256x256"/"apps"/"lsm.png",
   exe_dir()/".."/".."/"src"/"lsm-manager"/"lsm.png",
 };
 for(auto& c:candidates){std::error_code ec;auto p=fs::weakly_canonical(c,ec);
   if(fs::is_regular_file(p,ec))return p.string();}
 return "lsm";
}
bool is_our_manager_shortcut(const fs::path& file){
 std::ifstream in(file);if(!in)return false;
 std::string content((std::istreambuf_iterator<char>(in)),std::istreambuf_iterator<char>());
 return content.find("X-LSM-Manager=true")!=std::string::npos;
}
} // namespace
bool create_manager_desktop_shortcut(std::string& out_path,std::string& err){
 fs::path dir=real_desktop_dir();
 std::error_code ec;fs::create_directories(dir,ec);
 if(!fs::is_directory(dir,ec)){err="desktop directory is not available: "+dir.string();return false;}
 fs::path manager=exe_dir()/"LsmManager";
 if(!fs::is_regular_file(manager,ec))
   manager=fs::path(core::linux_home_dir())/".local"/"bin"/"LsmManager";
 std::string exec=env_prefix()+exec_quote(manager.string());
 std::string base=isolated_instance()
   ? "Linux Subsystem for macOS ("+core::resolve_vm_name()+")"
   : "Linux Subsystem for macOS";
 std::string content="[Desktop Entry]\nType=Application\nVersion=1.0\n"
   "Name="+base+"\n"
   "Comment=Like WSL — but for macOS apps\n"
   "Exec="+exec+"\n"
   "Icon="+manager_icon()+"\n"
   "Terminal=false\nCategories=Utility;\nStartupWMClass=LsmManager\n"
   "X-LSM-Manager=true\n";
 // Never clobber a foreign file: update ours in place, else number the name.
 fs::path file;
 for(int i=0;i<100;++i){
   fs::path cand=dir/(base+(i?" ("+std::to_string(i+1)+")":"")+".desktop");
   if(!fs::exists(cand,ec)||is_our_manager_shortcut(cand)){file=cand;break;}
 }
 if(file.empty()){err="no free shortcut name on the desktop";return false;}
 if(!write_desktop_preserving(file,content)){err="cannot place shortcut at "+file.string();return false;}
 ::chmod(file.c_str(),0755); // executable: KDE/GNOME trust the launcher
 out_path=file.string();err.clear();return true;
}

} // namespace lsm::runtime
