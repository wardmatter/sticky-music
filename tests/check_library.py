"""Exercise MA request construction and responses with the compiled project's ArduinoJson headers."""
import tempfile
from pathlib import Path
import subprocess
root=Path(__file__).resolve().parents[1]
ns={'__file__':str(root/'tests/check_ui.py')}
exec((root/'tests/check_ui.py').read_text().split('with tempfile.TemporaryDirectory')[0],ns)
src=(root/'components/sticky_music/sticky_ma.h').read_text()
src=src[src.index('enum class MaTask'):]
src=src[:src.index('  void setup()')]+src[src.index('  bool connected()'):]
src=src[:src.index('  bool poll_pair()')]+src[src.index('  void request_queue('):]
stub=ns['stub'].replace('void save(T*){}','bool save(T*){return true;}')+'''
#include <deque>
#define ESP_LOGI(...) ((void)0)
#include <ArduinoJson.h>
struct MaCredentials {char server[128],token[4096];};
struct MaPortal {struct Submission{std::string server,token;};void close(std::string){}} ma_portal;
'''
touch=(root/'components/sticky_music/sticky_gt911.h').read_text()
stub+=r'''
#define ESP_LOGW(...) ((void)0)
#define ESP_LOGD(...) ((void)0)
namespace esphome::i2c {
 constexpr int ERROR_OK=0;
 struct I2CBus {
  int x=0,y=0;
  bool down=true;
  int write(int,const uint8_t*,size_t){return 0;}
  int read(int,uint8_t *data,size_t size){
    if (size==1) *data=down?0x81:0x80;
    else {assert(size==8);data[1]=x;data[2]=x>>8;data[3]=y;data[4]=y>>8;}
    return 0;
  }
 };
}
''' + touch[touch.index('struct StickyGt911'):touch.index('  void hold_interrupt_low')] + touch[touch.index('  static int little_endian'):]
test=r'''
int main(){
 auto &m=sticky_ma;m.token="test";
 m.players();assert(m.begin());
 m.handle(200,R"json([{"player_id":"test","name":"Kitchen","playback_state":"playing"},{"player_id":"device","display_name":"CD Player","hide_in_ui":true}])json");
 assert(ui.players.size()==1 && ui.selected==0 && ui.page==Page::Playing);
 assert(m.begin() && m.active.task==MaTask::Status);m.handle(200,"{}");
 ui.open_inputs(true);m.send_ui_command();assert(m.begin());
 assert(m.active.command=="music/live_sources" && m.active.args.find("player_id")!=std::string::npos);
 m.handle(200,R"json([{"id":"aux","name":"Line-in"}])json");
 assert(m.begin());assert(m.active.args=="{}");
 m.handle(200,R"json([{"id":"sendspin--abc://audio_source/123","name":"CD Player"},{"id":"aux","name":"Line-in","owner_player_id":"device"}])json");
 assert(ui.inputs[0].label()=="Line-in / CD Player");
 assert(ui.inputs.size()==2 && ui.inputs[1].name=="CD Player");
 assert(ui.preferred_input()=="aux");
 ui.save_input(ui.inputs[1].id);
 ui.page=Page::Playing;ui.switch_input();m.send_ui_command();assert(m.begin());
 m.handle(200,"[]");assert(m.begin());m.handle(200,R"json([{"id":"sendspin--abc://audio_source/123","name":"CD Player"}])json");
 assert(m.begin());assert(m.active.command=="players/cmd/select_source" && m.active.args.find("audio_source/123")!=std::string::npos);
 m.busy=false;ui.command=Command::Resume;m.send_ui_command();assert(m.begin());
 assert(m.active.command=="player_queues/resume");
 m.busy=false;ui.player().members={"member"};ui.volume_request("_set",64);m.send_ui_command();assert(m.begin());
 assert(m.active.command=="players/cmd/group_volume" && m.active.args.find("64")!=std::string::npos);
 m.busy=false;ui.volume_request("_mute",1,"member");m.send_ui_command();assert(m.begin());
 assert(m.active.command=="players/cmd/volume_mute" && m.active.args.find("member")!=std::string::npos && m.active.args.find("true")!=std::string::npos);
 m.busy=false;ui.category=MusicUI::Category::Albums;ui.favorites=true;ui.command=Command::Letters;
 m.send_ui_command();assert(m.begin());assert(m.active.command=="music/albums/letter_index");
 m.handle(200,R"json([{"letter":"B","offset":23},{"letter":"#","offset":0}])json");
 assert(ui.letters[1]==23 && ui.letters[26]==0);
 ui.jump(1);m.send_ui_command();assert(m.begin());assert(m.active.command=="music/albums/library_items");
 assert(m.active.args.find("\"offset\":23")!=std::string::npos);
 m.handle(200,R"json([{"name":"周杰倫 夜に駆ける 한글","uri":"library://album/1"}])json");
 assert(ui.items[0].name=="周杰倫 夜に駆ける 한글");
 ui.sort_library(false);m.send_ui_command();assert(m.begin());
 assert(m.active.args.find("timestamp_added")!=std::string::npos && m.active.args.find("desc")!=std::string::npos);
 for(auto cat:{MusicUI::Category::Playlists,MusicUI::Category::Radio}) {
   ui.category=cat;ui.page=Page::Letters;ui.command=Command::Letters;ui.index_loading=true;
   for(auto &i:ui.letters)i=-1;
   m.busy=false;m.jobs.clear();m.send_ui_command();assert(m.begin());
   assert(m.active.command==ui.collection()+"/library_items");
   std::string page="[";
   for(int i=0;i<24;i++)page+=std::string(i?",":"")+R"({"name":"abc"})";
   m.handle(200,page+"]");assert(m.begin() && m.active.offset==24);
   m.handle(200,R"([{"name":"Jazz"},{"name":"周杰倫"}])");
   assert(ui.letters[0]==0 && ui.letters[9]==24 && ui.letters[26]==25 && !ui.index_loading);
   ui.jump(9);assert(ui.offset==24 && !ui.by_date);
 }
 // Synthetic GT911 press, horizontal move and release during an e-paper refresh.
 m.busy=false;m.jobs.clear();ui.page=Page::Playing;ui.player().members.clear();ui.player().volume=31;
 Display display;Font font=20;esphome::wifi::WiFiComponent wifi;
 ui.draw(display,&font,&font,&display,&display,true,wifi);
 auto &touch=sticky_touch;touch.address=0x5d;touch.max_x=480;touch.max_y=800;touch.reset_complete=true;
 esphome::i2c::I2CBus bus;int x=0,y=0;
 auto drag=[&](int end){
   bus.down=true;bus.x=100;bus.y=799-455;
   assert(!touch.poll(bus,x,y,false));
   bus.x=end;assert(!touch.poll(bus,x,y,false));
   bus.down=false;assert(touch.poll(bus,x,y,false));
   assert(ui.tap(x,y,true,false,touch.moved?touch.end_x:-1,touch.end_x));
   m.send_ui_command();
 };
 drag(216);assert(ui.player().volume==50);
 drag(128);assert(ui.player().volume==30);
 assert(m.jobs.size()==1 && m.begin());
 assert(m.active.command=="players/cmd/volume_set");
 JsonDocument sent;assert(!deserializeJson(sent,m.body()));
 assert(sent["args"]["volume_level"].as<int>()==30 && sent["args"]["player_id"]=="test");
 m.handle(200,"null");m.refresh_volume();assert(m.jobs.empty());
 esphome::now+=600;m.refresh_volume();assert(m.begin());
 assert(m.active.command=="players/all");
 m.handle(200,R"json([{"player_id":"test","volume_level":24}])json");
 assert(ui.player().volume==24);

 // Check the complete preset cycle against an active group queue.
 bool shuffle=false,autoplay=false;
 std::string repeat="off";
 auto snapshot=[&](){
   JsonDocument state;
   state["queue_id"]="group-a";state["repeat_mode"]=repeat;
   state["shuffle_enabled"]=shuffle;state["autoplay_enabled"]=autoplay;
   std::string body;serializeJson(state,body);return body;
 };
 for(int i=1;i<=5;++i) {
   ui.command=Command::Mode;m.send_ui_command();assert(m.begin() && m.active.task==MaTask::ModeRead);
   m.handle(200,snapshot());
   while(m.pending(MaTask::ModeWrite)) {
     assert(m.begin() && m.active.task==MaTask::ModeWrite);
     assert(!deserializeJson(sent,m.active.args) && sent["queue_id"]=="group-a");
     if(m.active.command=="player_queues/repeat") repeat=sent["repeat_mode"].as<std::string>();
     else if(m.active.command=="player_queues/shuffle") shuffle=sent["shuffle_enabled"].as<bool>();
     else {assert(m.active.command=="player_queues/autoplay");autoplay=sent["autoplay_enabled"].as<bool>();}
     assert(!(autoplay && repeat!="off"));
     m.handle(200,"null");
   }
   assert(shuffle==(i==1) && repeat==(i==2?"one":i==3?"all":"off") && autoplay==(i==4));
   assert(m.begin() && m.active.task==MaTask::Status);
   m.handle(200,snapshot());assert(ui.player().mode==i%5);
 }
 ui.epoch=1800000000U;
 for(int n:MusicUI::durations) {
   ui.page=Page::PlaybackTimer;ui.command=Command::TimerSet;ui.timer_choice=n;
   m.send_ui_command();assert(m.begin());
   assert(m.active.command==(n?"players/sleep_timer/set":"players/sleep_timer/clear"));
   assert(!deserializeJson(sent,m.active.args) && sent["player_id"]=="test");
   if(n) assert(sent["seconds"]==60*n);else assert(sent["seconds"].isNull());
   m.handle(200,n?std::to_string(ui.epoch+n*60)+".25":"null");
   assert(ui.page==Page::Playing && ui.timer_remaining()==n);
   if(n) {ui.epoch+=60;assert(ui.timer_remaining()==n-1);}
 }
 m.read_timer();assert(m.begin() && m.active.command=="players/sleep_timer/get");
 m.handle(200,std::to_string(ui.epoch+900));assert(ui.timer_remaining()==15);
 m.read_timer();assert(m.begin());m.handle(200,"null");assert(ui.timer_remaining()==0);

 // Party uses one shared MA destination. Do not show the Google TV invitation.
 ui.player().label="Studio";
 ui.player().group="Hall";
 ui.go(Page::Party);m.send_ui_command();
 auto reply=[&](const char *cmd, const char *body) {
   assert(m.begin() && m.active.command==cmd);
   return m.handle(200,body);
 };
 reply("player_queues/get_active_queue",R"({"queue_id":"group-queue"})");
 reply("party/player",R"("Google TV")");
 assert(ui.invite.empty() && ui.party_mismatch && m.jobs.empty());
 ui.draw(display,&font,&font,&display,&display,true,wifi);
 assert(ui.tap(230,550,true,true) && ui.command==Command::SwitchParty);
 auto check_switch=[&](){
   m.send_ui_command();
   reply("config/providers",R"([{"domain":"party","instance_id":"party-x","enabled":true,"values":{"mode":{"value":"venue"}}}])");
   reply("party/player",R"("Google TV")");
 };
 auto retry=[&](){
   assert(m.jobs.empty() && ui.invite.empty() && !ui.party_mismatch);
   ui.go(Page::Party);m.send_ui_command();
   reply("player_queues/get_active_queue",R"({"queue_id":"group-queue"})");
   reply("party/player",R"("Google TV")");
   assert(ui.party_mismatch);
   ui.command=Command::SwitchParty;
 };
 check_switch();
 esphome::now+=5001;
 reply("player_queues/get_active_queue",R"({"queue_id":"group-queue","state":"idle"})");
 retry();
 check_switch();
 reply("player_queues/get_active_queue",R"({"queue_id":"group-queue","state":"playing"})");
 retry();
 for(auto blocked:{R"({"queue_id":"Google TV","state":"playing"})",
                   R"({"queue_id":"Google TV","state":"paused"})",
                   R"({"queue_id":"new-group","state":"playing"})",
                   R"({"queue_id":"Google TV"})","null"}) {
   check_switch();
   reply("player_queues/get_active_queue",R"({"queue_id":"group-queue","state":"idle"})");
   reply("player_queues/get_active_queue",blocked);
   retry();
 }
 check_switch();
 reply("player_queues/get_active_queue",R"({"queue_id":"group-queue","state":"idle"})");
 reply("player_queues/get_active_queue",R"({"queue_id":"other-group","state":"idle"})");
 reply("player_queues/get",R"({"queue_id":"Google TV","state":"paused"})");
 retry();
 check_switch();
 reply("player_queues/get_active_queue",R"({"queue_id":"group-queue","state":"idle"})");
 reply("player_queues/get_active_queue",R"({"queue_id":"other-group","state":"idle"})");
 reply("player_queues/get",R"({"queue_id":"Google TV","state":"idle"})");
 assert(m.begin() && m.active.command=="config/providers/save");
 assert(!deserializeJson(sent,m.body()));
 assert(sent["args"]["instance_id"]=="party-x" && sent["args"]["values"]["player"]=="group-queue");
 assert(sent["args"]["values"].size()==1);
 std::string actual=sent["args"]["values"]["player"].as<std::string>();
 m.handle(200,"{}");
 assert(!m.begin());esphome::now+=1200;
 reply("player_queues/get_active_queue",R"({"queue_id":"group-queue"})");
 reply("party/player",R"("Google TV")");
 assert(!m.begin() && !ui.party_mismatch);esphome::now+=2400;
 reply("player_queues/get_active_queue",R"({"queue_id":"group-queue"})");
 assert(m.begin() && m.active.command=="party/player");m.handle(503,"");
 assert(!m.begin());esphome::now+=3600;
 reply("player_queues/get_active_queue",R"({"queue_id":"group-queue"})");
 reply("party/player",("\""+actual+"\"").c_str());
 reply("party/url",R"("https://example.org/join")");
 assert(ui.invite.empty());
 reply("party/player",R"("group-queue")");
 assert(ui.invite=="https://example.org/join" && ui.party_speaker=="Studio + Hall");
 ui.go(Page::Party);m.send_ui_command();
 reply("player_queues/get_active_queue",R"({"queue_id":"group-queue"})");
 reply("party/player",R"("group-queue")");
 reply("party/url",R"("https://example.org/join")");
 reply("party/player",R"("Google TV")");
 assert(ui.invite.empty() && ui.party_mismatch);
 ui.command=Command::SwitchParty;m.send_ui_command();
 assert(m.begin());ui.go(Page::Playing);
 m.handle(200,R"([{"domain":"party","instance_id":"party-x"}])");
 assert(m.jobs.empty() && ui.invite.empty());


}
'''
ui=ns['ui']
with tempfile.TemporaryDirectory() as tmp:
    exe=Path(tmp)/'ma'
    subprocess.run(['c++','-std=c++20',f'-I{root}/.esphome/build/sticky-music/managed_components/bblanchon__arduinojson/src','-x','c++','-','-o',exe],input=stub+ui[ui.index('enum class Page'):]+src+test,text=True,check=True)
    subprocess.run([exe],check=True)
print('MA checks passed')
