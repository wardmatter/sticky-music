"""Run the actual UI with a fake clock, display, and Wi-Fi adapter on a desktop."""
from pathlib import Path
import subprocess, tempfile

root = Path(__file__).resolve().parents[1]
ui = (root/'components/sticky_music/music_ui.h').read_text()
stub = r'''
#include <cassert>
#include <string>
#include <vector>
#include <cstring>
#include <algorithm>
#include <functional>
#include <cstdint>
namespace esphome {
uint32_t now=10000;
uint32_t millis(){return now;}
struct ESPPreferenceObject {
 template<class T> bool load(T*){return false;}
 template<class T> void save(T*){}
};
struct Preferences {
 template<class T> ESPPreferenceObject make_preference(unsigned,bool){return {};}
 void sync(){}
} storage, *global_preferences=&storage;
enum class Color {BLACK,WHITE};
namespace display {enum class TextAlign {TOP_LEFT,CENTER_LEFT,CENTER,CENTER_RIGHT};}
namespace wifi {
struct WiFiComponent {
 bool online=true;
 bool has_sta(){return true;}
 bool is_connected(){return online;}
 void enable(){online=true;}
 void disable(){online=false;}
 void clear_sta(){}
 WiFiComponent get_sta(){return *this;}
 std::string get_ssid(){return "Test";}
};
}
}
struct Setup {
 struct Network{std::string ssid;bool secured;};
 std::vector<Network> networks;
 std::string password,ssid,manual_ssid,message;
 bool entering_ssid=false,editing=false,scanning=false,connecting=false,changing=false,secured=true;
 int key_mode=0,offset=0;
 void scan(esphome::wifi::WiFiComponent&){}
 void connect(esphome::wifi::WiFiComponent&){}
} setup_ui;
namespace esphome::unicode {
 uint32_t extract_unicode_codepoint(const char* s,size_t* length) {*length=1;return (unsigned char)*s;}
}
struct Font {
 int size;
 Font(int n):size(n){}
 operator int()const{return size;}
 int get_height() const {return size==22?29:26;}
 struct Glyph {int offset_y,height;};
 Glyph g{6,15};
 Glyph *find_glyph(uint32_t code){return &g;}
};
struct Display {
 int get_width(){return 480;}
 int get_height(){return 800;}
 int get_size(){return 33;}
 void get_text_bounds(int,int,const char*s,Font*,esphome::display::TextAlign,int*,int*,int*w,int*){*w=strlen(s)*10;}
 #define EMPTY(name) template<class... T> void name(T...){}
 EMPTY(line) EMPTY(print) EMPTY(printf) EMPTY(fill) EMPTY(rectangle) EMPTY(filled_rectangle)
 EMPTY(horizontal_line) EMPTY(vertical_line) EMPTY(circle) EMPTY(filled_circle)
 EMPTY(filled_triangle) EMPTY(qr_code)
};
'''
tests = r'''
int main(){
 Display d;
 Font font=20;
 esphome::wifi::WiFiComponent wifi;
 auto render=[&](){
   ui.draw(d,&font,&font,&d,&d,true,wifi);
   for(auto &a:ui.targets){
     assert(a.left>=0 && a.top>=0 && a.left+a.width<=480 && a.top+a.height<=800);
     for(auto &b:ui.targets) if(&a!=&b)
       assert(a.left+a.width<=b.left || b.left+b.width<=a.left ||
              a.top+a.height<=b.top || b.top+b.height<=a.top);
   }
 };
 auto tap=[&](int x,int y){assert(ui.tap(x,y,wifi.online,true));render();};
 ui.accept_players({{"a","Alpha","idle"},{"b","Beta","playing","Song"}});
 assert(ui.players[0].entity=="b");
 render();
 assert(ui.page==Page::Playing && ui.player().entity=="b");
 tap(240,310); assert(ui.control_action=="media_play_pause");
 tap(412,310); assert(ui.control_action=="media_next_track");
 tap(65,310); assert(ui.control_action=="media_previous_track");
 ui.player().volume=40;render();
 // Each edge and center belongs to the same discrete preset.
 for(int i=0;i<10;++i) {
   for(int x:{22+436*i/10,22+436*(i+1)/10-1,22+(2*i+1)*436/20}) {
     tap(x,455);assert(ui.volume_value==10*(i+1));
   }
 }
 tap(216,455);assert(ui.volume_action=="volume_set" && ui.volume_value==50);
 assert(ui.player().volume==50);
 assert(ui.tap(100,455,true,false,128));assert(ui.player().volume==30);
 assert(ui.tap(100,455,true,false,216));assert(ui.player().volume==50);
 assert(ui.tap(100,455,true,true,462));assert(ui.volume_value==100);render();
 assert(!ui.tap(374,390,true,true,285));
 tap(374,390);assert(ui.volume_action=="volume_mute" && ui.volume_value==1);
 tap(430,378);assert(ui.page==Page::Mixer);tap(45,43);
 tap(403,548);assert(ui.command==Command::Mode);
 tap(404,548);assert(ui.page==Page::PlaybackTimer && ui.command==Command::TimerGet);
 for(int i=0;i<6;++i) {
   tap(237,209+i*77);assert(ui.command==Command::TimerSet && ui.timer_choice==MusicUI::durations[i]);
 }
 tap(34,36);assert(ui.page==Page::Playing);
 tap(80,655);assert(ui.page==Page::Queue);tap(373,130);assert(ui.page==Page::History);
 tap(50,47);assert(ui.page==Page::Playing);
 auto source_x=[](){for(auto &t:ui.targets) if(t.label=="@@c" || t.label=="@@M")return t.left+t.width/2;return -1;};
 tap(source_x(),42);assert(ui.quick_input && ui.command==Command::Inputs);
 ui.inputs_loading=false;ui.player().active_source="aux";render();tap(source_x(),42);
 assert(ui.command==Command::Resume);
 ui.accept_players({{"a","Alpha","playing"},{"b","Beta","idle"}});
 assert(ui.player().entity=="b" && ui.selected==1 && ui.player().recent=="Song");
 ui.player().sources.resize(7,{"src","Radio"});
 ui.player().history.resize(6,"Name");
 ui.items.resize(6,{"Title","uri"});
 ui.queue_items.resize(6,"Title");
 ui.offset=ui.queue_offset=6;
 ui.library_has_more=ui.queue_has_more=true;
 for(int i=0;i<=int(Page::Letters);++i){ui.page=Page(i);render();}
 ui.page=Page::Playing;render();
 tap(145,750);tap(183,120);ui.loading=false;tap(423,120);
 assert(ui.page==Page::Sources && ui.command==Command::Inputs);
 ui.inputs_loading=false;
 ui.inputs={{"cd","CD Player"},{"aux","Line-in"}};
 assert(ui.preferred_input()=="aux");render();tap(400,279);assert(ui.preferred_input()=="cd");
 tap(50,279);assert(ui.command==Command::Source && ui.source_id=="cd");
 tap(170,123);assert(ui.favorites && ui.category==MusicUI::Category::Playlists);
 ui.loading=false;tap(113,121);assert(ui.collection()=="music/albums");
 ui.loading=false;tap(320,186);assert(ui.page==Page::Keyboard);tap(55,39);
 tap(102,675);assert(ui.by_date && ui.descending);
 ui.loading=false;tap(237,675);assert(ui.by_date && !ui.descending);
 ui.loading=false;tap(102,675);assert(!ui.by_date && !ui.descending);
 ui.loading=false;tap(168,675);assert(ui.descending);
 ui.loading=false;tap(42,675);assert(ui.page==Page::Letters && ui.index_loading);
 ui.index_loading=false;ui.letters[0]=3;ui.letters[26]=91;render();
 assert(!ui.tap(120,182,true,true));tap(55,182);
 assert(ui.offset==3 && !ui.favorites && ui.command==Command::Browse);
 ui.loading=false;render();tap(221,675);assert(ui.offset==0);
 tap(424,750);tap(220,430);assert(ui.page==Page::SleepOptions);
 assert(!ui.editing_deep);
 for(int i=0;i<5;i++){
   tap(100,180+i*72);assert(ui.idle_index==i && ui.timeout_index==3);
   esphome::now=(i==4?1:MusicUI::minutes[i]*60000U)-1;
   assert(!ui.idle_due()); ++esphome::now; assert(ui.idle_due()==(i!=4));
 }
 tap(30,35);tap(220,510);assert(ui.editing_deep);
 for(int i=0;i<5;i++){
   tap(100,180+i*72);assert(ui.timeout_index==i && ui.idle_index==4);
   esphome::now=i==4?7200000:MusicUI::minutes[i]*60000U;
   assert(ui.idle_due()==(i!=4));
   ui.sleeping=true;assert(ui.deep_due()==(i!=4));ui.sleeping=false;
 }
 esphome::now=10000;tap(100,396);tap(30,35);
 tap(220,430);tap(100,324);tap(30,35);tap(70,266);tap(303,186);
 assert(ui.mapping.playback);
 for(int presses=1; presses<=3; ++presses) {
   for(int n=0;n<presses;++n) {ui.count_power(); esphome::now+=150;}
   if(presses<3) assert(!ui.finish_power(false));
   esphome::now+=410;assert(ui.finish_power(false));
   assert(ui.control_action==(presses==1?"media_play_pause":presses==2?"media_next_track":"media_previous_track"));
 }
 tap(350,473);ui.side_pair(1);assert(ui.control_action=="media_previous_track");
 ui.side_pair(2);assert(ui.control_action=="media_next_track");
 tap(50,473);assert(!ui.mapping.tracks);
 esphome::now=1199999;assert(!ui.idle_due());
 esphome::now++;assert(ui.idle_due());
 tap(50,50);tap(50,350);assert(ui.sleeping && !wifi.online && ui.targets.empty());
 esphome::now=1799999;assert(!ui.deep_due());
 esphome::now++;assert(ui.deep_due());
 ui.deep_notice=true;render();assert(ui.deep_drawn==esphome::now && ui.targets.empty());
 assert(!ui.wake_tap());esphome::now+=2000;
 assert(!ui.wake_tap());esphome::now+=250;assert(!ui.wake_tap());
 esphome::now+=250;assert(ui.wake_tap());
 ui.wake(wifi); assert(!ui.deep_notice && !ui.deep_due() && wifi.online && ui.waking && !ui.sleeping && !ui.idle_due());
 ui.waking=false;
 setup_ui.changing=true;setup_ui.networks.resize(10,{"wifi",true});render();
 tap(50,140);
 for(int i=0;i<4;++i){setup_ui.key_mode=i;render();}
 tap(130,250);assert(setup_ui.password=="1");
 setup_ui={};ui=MusicUI{};
 std::vector<MusicPlayer> seven;
 for(int i=0;i<7;i++) seven.push_back({std::to_string(i),std::to_string(i),"idle"});
 ui.accept_players(seven);ui.go(Page::Speakers);render();tap(330,670);assert(ui.speaker_offset==6);
 tap(100,670);assert(ui.speaker_offset==0);
 auto sixth=ui.players[ui.speaker_rows[5]].entity;
 tap(120,600);assert(ui.player().entity==sixth);
 auto remembered=ui.last_player;
 ui=MusicUI{};ui.last_player=remembered;
 ui.accept_players({});assert(ui.startup_pending);
 ui.accept_players(seven);assert(ui.page==Page::Playing && ui.player().entity==sixth);
 ui.go(Page::Speakers);ui.accept_players(seven);assert(ui.page==Page::Speakers);
 ui=MusicUI{};ui.last_player=remembered;
 MusicPlayer lead{"l","Kitchen","playing","Song"}, child{"c","Hall","playing"};
 MusicPlayer extra{"e","Study","idle"}, other{"o","Office","idle"};
 lead.volume=20;child.volume=40;lead.group_level=30;lead.members={"c"};lead.compatible={"c","e"};
 ui.accept_players({child,lead,extra,other});
 assert(ui.player().entity=="l" && ui.last_player.id==sixth);
 ui=MusicUI{};ui.remember_player("c");
 ui.accept_players({child,lead,extra,other});
 assert(ui.speaker_rows.size()==3 && ui.players[ui.speaker_rows[0]].entity=="l");
 render();assert(ui.page==Page::Playing && ui.player().entity=="l");
 ui.side_pair(1);assert(ui.volume_target=="l" && ui.volume_action=="group_volume_up");
 // Each edge and center belongs to the same discrete preset.
 for(int i=0;i<10;++i) {
   for(int x:{22+436*i/10,22+436*(i+1)/10-1,22+(2*i+1)*436/20}) {
     tap(x,455);assert(ui.volume_value==10*(i+1));
   }
 }
 tap(216,455);assert(ui.volume_action=="group_volume" && ui.volume_target=="l");
 tap(374,390);assert(ui.volume_action=="group_volume_mute");
 tap(430,378);assert(ui.page==Page::Mixer);
 tap(115,341);assert(ui.volume_action=="volume_set" && ui.volume_target=="c");
 tap(97,186);assert(ui.volume_action=="volume_set" && ui.volume_target=="l");
 tap(60,41);
 tap(360,660);assert(ui.page==Page::Group && ui.targets.size()==9);
 tap(375,260);
 assert(ui.command==Command::Group && ui.group_add && ui.group_pending);
 assert(ui.group_target=="l" && ui.group_member=="e");
 assert(!ui.tap(375,260,true,true));
 ui.group_check=true;ui.group_sent=esphome::millis();
 extra.parent="l";
 ui.accept_players({lead,child,extra,other});render();
 assert(ui.speaker_rows.size()==2 && !ui.group_pending && ui.group_notice=="Speaker added");
 tap(375,206);assert(ui.command==Command::Group && !ui.group_add && ui.group_member=="c");
 lead.members.clear();ui.group_check=true;
 ui.accept_players({lead,child,extra,other});render();
 assert(!ui.group_pending && ui.group_notice=="Speaker removed" && ui.speaker_rows.size()==3);
 lead.fixed={"e"};ui.accept_players({lead,child,extra,other});render();
 assert(!ui.tap(375,206,true,true));
 lead.state=extra.state="paused";ui.accept_players({lead,child,extra,other});
 assert(ui.speaker_rows.size()==4);
 ui.select_speaker("e");lead.state="playing";ui.accept_players({lead,child,extra,other});
 assert(ui.player().entity=="l");
 std::vector<MusicPlayer> many{lead,extra};
 for(int i=0;i<12;++i) {
   std::string id="id"+std::to_string(i);
   many[0].compatible.push_back(id);many.push_back({id,id,"idle"});
 }
 ui.accept_players(many);render();tap(360,660);tap(377,630);
 assert(ui.group_offset==6);tap(60,627);assert(ui.group_offset==0);
}
'''
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp)/'ui'
    subprocess.run(['c++','-std=c++20','-x','c++','-','-o',str(exe)],
                   input=stub+ui[ui.index('enum class Page'):]+tests,text=True,check=True)
    subprocess.run([exe],check=True)
print('UI checks passed')
