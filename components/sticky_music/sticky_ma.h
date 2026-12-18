#pragma once

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <esp_random.h>
#include "esphome/components/json/json_util.h"
#include "esphome/components/web_server_base/web_server_base.h"
#include "esphome/core/preferences.h"
#include "music_ui.h"

struct MaCredentials {
  char server[192]{};
  char token[1536]{};
};

class MaPortal final : public AsyncWebHandler {
 public:
  struct Submission { std::string server, token; };
  std::mutex lock;
  std::string pin, status;
  Submission submission;
  uint32_t opened = 0;
  unsigned wrong_codes = 0;
  std::string body;
  bool oversized = false;

  bool open_now() const {
    return !pin.empty() && esphome::millis() - opened < 180000;
  }

  std::string open() {
    std::lock_guard guard(lock);
    char code[7];
    snprintf(code, sizeof(code), "%06u", unsigned(esp_random() % 1000000));
    pin = code;
    opened = esphome::millis();
    wrong_codes = 0;
    status = "Waiting for sign-in";
    submission = {};
    return pin;
  }

  void close(std::string value) {
    std::lock_guard guard(lock);
    pin.clear();
    status = std::move(value);
  }

  bool expire() {
    std::lock_guard guard(lock);
    if (status == "Too many incorrect codes. Open pairing again.") {
      status = "Pairing closed.";
      return true;
    }
    if (pin.empty() || open_now() || status == "Checking Music Assistant") return false;
    pin.clear();
    status = "Pairing expired. Open it again on the Sticky.";
    return true;
  }

  Submission take() {
    std::lock_guard guard(lock);
    auto result = std::move(submission);
    submission = {};
    return result;
  }

  static bool valid_server(const std::string &server) {
    const size_t start = server.rfind("https://", 0) == 0 ? 8 :
                         server.rfind("http://", 0) == 0 ? 7 : 0;
    return start && server.size() > start && server.size() < sizeof(MaCredentials::server) &&
           server[start] != '/' && server.find_first_of("@?#\\\r\n\t ") == std::string::npos &&
           std::all_of(server.begin(), server.end(), [](unsigned char ch) { return ch >= 33 && ch <= 126; });
  }

  static bool valid_token(const std::string &token) {
    return token.size() > 30 && token.size() < sizeof(MaCredentials::token) &&
           std::all_of(token.begin(), token.end(), [](unsigned char ch) {
             return std::isalnum(ch) || ch == '-' || ch == '_' || ch == '.';
           });
  }

  bool canHandle(AsyncWebServerRequest *request) const override {
    char path[AsyncWebServerRequest::URL_BUF_SIZE];
    const auto uri = request->url_to(path);
    return (request->method() == HTTP_GET && (uri == "/ma/setup" || uri == "/ma/status")) ||
           (request->method() == HTTP_POST && uri == "/ma/connect");
  }

  void handleBody(AsyncWebServerRequest *, uint8_t *data, size_t len, size_t index, size_t total) override {
    if (index == 0) {
      body.clear();
      oversized = total > 2300;
    }
    if (!oversized && body.size() + len <= 2300) body.append(reinterpret_cast<const char *>(data), len);
    else oversized = true;
  }

  void handleRequest(AsyncWebServerRequest *request) override {
    std::lock_guard guard(lock);
    char path[AsyncWebServerRequest::URL_BUF_SIZE];
    const auto uri = request->url_to(path);
    if (uri == "/ma/status") {
      const auto reply = esphome::json::build_json([&](JsonObject object) { object["status"] = status; });
      request->send(200, "application/json", reply.c_str());
      return;
    }
    if (!open_now()) {
      body.clear();
      request->send(403, "text/plain", "Open pairing on the Sticky first.");
      return;
    }
    if (uri == "/ma/setup") {
      auto *response = request->beginResponse(200, "text/html", page);
      response->addHeader("Cache-Control", "no-store");
      response->addHeader("X-Frame-Options", "DENY");
      request->send(response);
      return;
    }
    if (oversized) {
      body.clear();
      request->send(413, "text/plain", "Request too large");
      return;
    }
    JsonDocument json;
    const auto decoded = deserializeJson(json, body);
    body.clear();
    if (decoded || (json["pin"] | "") != pin) {
      if (++wrong_codes >= 8) {
        pin.clear();
        status = "Too many incorrect codes. Open pairing again.";
      }
      request->send(403, "text/plain", "Use the code shown on the Sticky.");
      return;
    }
    if (status == "Checking Music Assistant") {
      request->send(409, "text/plain", "A connection is already being checked.");
      return;
    }
    std::string server = json["server"] | "", token = json["token"] | "";
    if (!valid_server(server) || !valid_token(token)) {
      request->send(400, "text/plain", "Invalid Music Assistant server or session.");
      return;
    }
    while (server.back() == '/') server.pop_back();
    submission = {std::move(server), std::move(token)};
    status = "Checking Music Assistant";
    request->send(202, "text/plain", "Checking Music Assistant");
  }

  inline static constexpr char page[] = R"HTML(<!doctype html>
<meta charset=utf-8><meta name=viewport content="width=device-width,initial-scale=1">
<title>Connect Sticky Music</title>
<style>
body{font:16px system-ui;margin:0;background:#f4f4ef;color:#21231f}main{max-width:25rem;margin:8vh auto;padding:1.4rem}
h1{font-size:1.85rem}label{display:block;margin:.9rem 0}input,button{font:inherit;width:100%;box-sizing:border-box;padding:.8rem;margin:.2rem 0;border-radius:.45rem;border:1px solid #74766b}
button{background:#222;color:white;border:0;margin-top:1rem}p,small{line-height:1.5}#status{font-weight:600}
</style>
<main><h1>Connect Sticky Music</h1><p>Sign in to Music Assistant. Your password goes to the Music Assistant server and is not saved on the Sticky.</p>
<form id=pair>
<label>Music Assistant address<input id=server type=url required placeholder="http://music-assistant.local:8095"></label>
<label>Music Assistant username<input id=user required autocomplete=username></label>
<label>Password<input id=password type=password required autocomplete=current-password></label>
<label>Code on the Sticky<input id=pin inputmode=numeric pattern="[0-9]{6}" maxlength=6 required></label>
<button id=submit>Connect</button></form><p id=status role=status></p>
<small>Use this setup page on a trusted local network. If your Music Assistant server supports HTTPS, use its HTTPS address.</small></main>
<script>
const pairForm=document.getElementById('pair');
const server=document.getElementById('server'),user=document.getElementById('user');
const password=document.getElementById('password'),pin=document.getElementById('pin');
const submit=document.getElementById('submit'),statusBox=document.getElementById('status');
const hash=location.hash.slice(1);
if (/^[0-9]{6}$/.test(hash)) {pin.value=hash;history.replaceState(null,'',location.pathname)}
pairForm.addEventListener('submit',async event=>{
 event.preventDefault();submit.disabled=true;statusBox.textContent='Signing in…';
 try {
  const url=new URL(server.value);
  if (!['http:','https:'].includes(url.protocol)||url.username||url.password||url.search||url.hash) throw Error('Enter the Music Assistant server address.');
  const base=url.href.replace(/\/$/,'');
  const response=await fetch(base+'/auth/login',{method:'POST',headers:{'Content-Type':'application/json'},credentials:'omit',redirect:'error',
   body:JSON.stringify({provider_id:'builtin',device_name:'Sticky Music',credentials:{username:user.value,password:password.value}})});
  const login=await response.json();
  password.value='';
  if(!response.ok||!login.success||!login.token) throw Error('Music Assistant rejected the sign-in. Check the username and password.');
  const result=await fetch('/ma/connect',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({server:base,token:login.token,pin:pin.value})});
  if(!result.ok) throw Error(await result.text());
  statusBox.textContent='Checking Music Assistant…';
  for(let i=0;i<18;i++){
   await new Promise(resolve=>setTimeout(resolve,600));
   const reply=await fetch('/ma/status',{cache:'no-store'});
   const state=await reply.json();
   statusBox.textContent=state.status;
   if(state.status==='Connected. Return to your Sticky.') {pairForm.hidden=true;break;}
   if(state.status!=='Checking Music Assistant') break;
  }
 }catch(e){password.value='';statusBox.textContent=e.message||'Could not connect.'}
 finally{submit.disabled=false}
});
</script>)HTML";
};

inline MaPortal ma_portal;

enum class MaTask { InputCheck, Volume, IndexPage, Index, Inputs, Group, Recent, Players, Verify, Status, QueueLookup, QueuePage, Library, Play, Control, ModeRead, ModeWrite, TimerRead, TimerWrite, PartyUrl, PartyPlayer, PartyQueue, PartyConfig, PartyRecheck, PartyTargetState, PartyCurrentState, PartyStoredState, PartySave };
struct MaRequest {
  MaTask task;
  std::string command;
  std::string args;
  std::string player;
  int offset = 0;
};

struct StickyMa {
  MaCredentials saved{};
  esphome::ESPPreferenceObject preference;
  std::deque<MaRequest> jobs;
  MaRequest active{MaTask::Players, {}, {}, {}};
  std::string server, token, authorization_header;
  MaPortal::Submission candidate;
  bool busy = false;
  static constexpr size_t PAGE_SIZE = 6;

  void setup() {
    preference = esphome::global_preferences->make_preference<MaCredentials>(0x53a20417U, true);
    if (preference.load(&saved)) {
      saved.server[sizeof(saved.server)-1] = 0;
      saved.token[sizeof(saved.token)-1] = 0;
      if (MaPortal::valid_server(saved.server) && MaPortal::valid_token(saved.token)) {
        server = saved.server;
        token = saved.token;
      }
    }
    esphome::web_server_base::global_web_server_base->add_handler(&ma_portal);
    esphome::web_server_base::global_web_server_base->init();
  }

  bool connected() const { return !token.empty(); }
  std::string url() const { return (active.task == MaTask::Verify ? candidate.server : server) + "/api"; }

  std::string body() const {
    JsonDocument doc;
    doc["message_id"] = "sticky";
    doc["command"] = active.command;
    JsonDocument args;
    if (!active.args.empty()) deserializeJson(args, active.args);
    if (args.is<JsonObjectConst>()) doc["args"] = args.as<JsonObjectConst>();
    else doc["args"].to<JsonObject>();
    std::string payload;
    serializeJson(doc, payload);
    return payload;
  }

  template<class F>
  static std::string arguments(F fill) {
    JsonDocument args;
    fill(args.to<JsonObject>());
    std::string out;
    serializeJson(args, out);
    return out;
  }

  void add(MaRequest request, bool priority = false) {
    if (priority) jobs.push_front(std::move(request));
    else jobs.push_back(std::move(request));
  }

  bool pending(MaTask task) const {
    return (busy && active.task == task) || std::any_of(jobs.begin(), jobs.end(), [task](const auto &job) {
      return job.task == task;
    });
  }

  void players(bool verify = false) {
    auto task = verify ? MaTask::Verify : MaTask::Players;
    if (pending(task) || (!verify && !connected())) return;
    add({task, "players/all", "{\"return_unavailable\":false,\"return_disabled\":false}", {}}, verify);
  }

  void refresh_volume() {
    if (!ui.volume_dirty || pending(MaTask::Volume) || pending(MaTask::Players)) return;
    if (esphome::millis()-ui.volume_changed_at<560) return;
    ui.volume_dirty=false;
    players();
  }

  std::string party_queue, pending_url, party_previous, party_instance;
  uint32_t party_checked_at=0, party_saved_at=0;
  int confirming_generation=-1;
  unsigned party_attempt=0;
  bool party_waiting=false;
  // The provider reload runs asynchronously. Retry only the read side.
  bool retry_party_read() {
    if(confirming_generation!=ui.party_generation || party_attempt>=3) return false;
    pending_url.clear();
    party_saved_at=esphome::millis();
    party_waiting=true;
    ++party_attempt;
    return true;
  }
  void check_stored_queue() {
    party_request(MaTask::PartyStoredState,"player_queues/get",
      arguments([&](JsonObject a){a["queue_id"]=party_previous;}));
  }
  bool party_stale(const MaRequest &req) const {
    return req.task>=MaTask::PartyUrl && (ui.sleeping || ui.waking || ui.page!=Page::Party ||
           ui.party_generation!=req.offset || req.player!=ui.entity());
  }
  void party_request(MaTask task, std::string command, std::string args="{}") {
    add({task,std::move(command),std::move(args),ui.party_target,ui.party_generation},true);
  }
  void check_party_queue() {
    party_request(MaTask::PartyQueue,"player_queues/get_active_queue",
      arguments([](JsonObject a){a["player_id"]=ui.party_target;}));
  }
  bool begin() {
    if (busy) return false;
    if(party_waiting && confirming_generation==ui.party_generation && ui.page==Page::Party &&
       !ui.sleeping && !ui.waking && ui.party_target==ui.entity() &&
       esphome::millis()-party_saved_at>=1200U*party_attempt) {
      party_waiting=false;
      check_party_queue();
    }
    while (!jobs.empty() && party_stale(jobs.front())) jobs.pop_front();
    if (jobs.empty()) return false;
    if(jobs.front().task==MaTask::PartySave && esphome::millis()-party_checked_at>5000U) {
      jobs.pop_front();
      ui.message="Check expired. Refresh Party.";
      return false;
    }
    active = std::move(jobs.front());
    jobs.pop_front();
    authorization_header = "Bearer " + (active.task == MaTask::Verify ? candidate.token : token);
    busy = true;
    return true;
  }

  bool poll_pair() {
    if (ma_portal.expire()) {
      ui.ma_pair_pin.clear();
      ui.ma_pair_status = "Pair again to open a new setup page.";
      return true;
    }
    if (!pending(MaTask::Verify)) {
      auto submitted = ma_portal.take();
      if (!submitted.token.empty()) {
        candidate = std::move(submitted);
        ui.ma_pair_status = "Checking Music Assistant...";
        players(true);
        return true;
      }
    }
    return false;
  }

  void request_queue(bool page) {
    auto type = page ? MaTask::QueueLookup : MaTask::Status;
    auto selected = std::string(ui.entity());
    if (selected.empty() || pending(type)) return;
    add({type, "player_queues/get_active_queue", arguments([&](JsonObject a){ a["player_id"] = selected; }),
         selected, ui.queue_offset}, page);
  }

  void forget(const std::string &message) {
    token.clear();
    authorization_header.clear();
    server.clear();
    saved = {};
    preference.save(&saved);
    esphome::global_preferences->sync();
    jobs.clear();
    ui.selected = -1;
    ui.remember_player("");
    ui.startup_pending=true;
    ui.inputs.clear();
    ui.player_names.clear();
    ui.input_player.clear();
    ui.inputs_loading=ui.loading=ui.index_loading=false;
    ui.items.clear();
    ui.players.clear();
    ui.speaker_rows.clear();
    ui.complete_group("");
    ui.page = Page::Connection;
    ui.players_loaded = false;
    ui.players_error = false;
    ui.next.clear();
    ui.invite.clear();
    ui.ma_pair_pin.clear();
    ui.ma_pair_status = message;
    ma_portal.close(message);
  }

  void history(const std::string &player, bool priority) {
    add({MaTask::Recent,"music/recently_played_items",arguments([&](JsonObject a) {
      a["queue_id"] = player;
      a["limit"] = 6;
      a["fully_played_only"] = false;
    }),player},priority);
  }

  // Playlist and radio controllers may lack /letter_index. Walk the same
  // sorted collection as the browser, retaining only the first 27 offsets.
  static constexpr int INDEX_BATCH=24;
  void index_page(int offset) {
    add({MaTask::IndexPage,ui.collection()+"/library_items",arguments([&](JsonObject a) {
      a["limit"]=INDEX_BATCH;
      a["offset"]=offset;
      a["sort_field"]="name";
      a["sort_direction"]=ui.descending && !ui.by_date?"desc":"asc";
      if(ui.favorites) a["favorite"]=true;
    }),ui.entity(),offset});
  }

  void read_timer() {
    std::string id=ui.entity();
    if(id.empty() || pending(MaTask::TimerRead) || pending(MaTask::TimerWrite)) return;
    add({MaTask::TimerRead,"players/sleep_timer/get",
      arguments([&](JsonObject a){a["player_id"]=id;}),id},true);
  }

  // MA exposes three separate settings. Only change flags that differ, and
  // disable repeat before enabling autoplay (and vice versa).
  bool mode_snapshot(JsonDocument &result, bool advance) {
    if(active.player!=ui.entity()) return false;
    const std::string queue=result["queue_id"]|"";
    if(queue.empty() || result["repeat_mode"].isNull()) return advance && failed(0);
    const bool shuffle=result["shuffle_enabled"]|false;
    const bool autoplay=result["autoplay_enabled"]|(result["dont_stop_the_music_enabled"]|false);
    const std::string repeat=result["repeat_mode"]|"off";
    int current=repeat=="one"?2:repeat=="all"?3:autoplay?4:shuffle?1:0;
    if(!advance) {
      bool changed=ui.player().mode!=current;
      ui.player().mode=current;
      return changed && ui.page==Page::Playing;
    }
    if(result["is_dynamic"]|false) return failed(0);
    const int mode=(current+1)%5;
    auto setting=[&](const char *cmd,const char *key,auto value) {
      add({MaTask::ModeWrite,std::string("player_queues/")+cmd,
        arguments([&](JsonObject a){a["queue_id"]=queue;a[key]=value;}),active.player,mode});
    };
    if(autoplay && mode!=4) setting("autoplay","autoplay_enabled",false);
    if(shuffle!=(mode==1)) setting("shuffle","shuffle_enabled",mode==1);
    const char *want=mode==2?"one":mode==3?"all":"off";
    if(repeat!=want) setting("repeat","repeat_mode",want);
    if(!autoplay && mode==4) setting("autoplay","autoplay_enabled",true);
    return false;
  }

  void send_ui_command() {
    const auto player = std::string(ui.entity());
    if (!connected()) return;
    if(!player.empty() && (ui.command==Command::Volume || ui.command==Command::Control ||
       ui.command==Command::Play || ui.command==Command::Source || ui.command==Command::Resume ||
       ui.command==Command::Group || ui.command==Command::Mode || ui.command==Command::TimerSet)) ui.remember_player(player);
    switch (ui.command) {
      case Command::Mode:
        if(!player.empty() && !pending(MaTask::ModeRead) && !pending(MaTask::ModeWrite))
          add({MaTask::ModeRead,"player_queues/get_active_queue",
            arguments([&](JsonObject a){a["player_id"]=player;}),player},true);
        break;
      case Command::TimerGet: read_timer();break;
      case Command::TimerSet: {
        if(player.empty() || pending(MaTask::TimerWrite)) break;
        const int mins=ui.timer_choice;
        jobs.erase(std::remove_if(jobs.begin(),jobs.end(),[](const auto &j){return j.task==MaTask::TimerRead;}),jobs.end());
        add({MaTask::TimerWrite,mins?"players/sleep_timer/set":"players/sleep_timer/clear",
          arguments([&](JsonObject a){
            a["player_id"]=player;
            if(mins) a["seconds"]=mins*60;
          }),player,mins},true);
        break;
      }
      case Command::Group:
        if (ui.group_pending && !pending(MaTask::Group))
          add({MaTask::Group,"players/cmd/set_members",arguments([](JsonObject a) {
            a["target_player"]=ui.group_target;
            a[ui.group_add ? "player_ids_to_add" : "player_ids_to_remove"].to<JsonArray>().add(ui.group_member);
          }),ui.group_target},true);
        break;
      case Command::History: history(player,true); break;
      case Command::Source:
        if (!player.empty()) add({MaTask::Control,"players/cmd/select_source",arguments([&](JsonObject a) {
          a["player_id"] = player;
          a["source"] = ui.source_id;
        }),player},true);
        break;
      case Command::Discover: players(); break;
      case Command::Queue: request_queue(false); break;
      case Command::QueuePage: request_queue(true); break;
      case Command::Volume: {
        auto target=ui.volume_target;
        const auto action=ui.volume_action;
        if (target.empty()) break;
        // A new slider position supersedes older unsent positions for this output.
        if (action=="volume_set" || action=="group_volume") {
          jobs.erase(std::remove_if(jobs.begin(),jobs.end(),[&](const auto &req){
            return req.task==MaTask::Volume && req.player==target && req.command=="players/cmd/"+action;
          }),jobs.end());
        }
        add({MaTask::Volume,"players/cmd/"+action,arguments([&](JsonObject a) {
          a["player_id"]=target;
          if (action=="group_volume" || action=="volume_set") a["volume_level"]=ui.volume_value;
          if (action=="volume_mute" || action=="group_volume_mute") a["muted"]=bool(ui.volume_value);
        }),target},true);
        break;
      }
      case Command::Resume:
        add({MaTask::Control,"player_queues/resume",arguments([&](JsonObject a){
          a["queue_id"]=player;
        }),player},true);
        break;
      case Command::Inputs:
        // Include global audio inputs and the selected player's local inputs.
        add({MaTask::Inputs,"music/live_sources","{}",player,1},true);
        add({MaTask::Inputs,"music/live_sources",arguments([&](JsonObject a){
          a["player_id"]=player;
        }),player},true);
        break;
      case Command::Letters:
      case Command::Browse: {
        bool index=ui.command==Command::Letters;
        if(index && !ui.server_index()) {
          index_page(0);
          break;
        }
        add({index ? MaTask::Index : MaTask::Library,
             ui.collection()+(index ? "/letter_index" : "/library_items"),
             arguments([&](JsonObject a) {
               if (!index) {
                 a["limit"]=PAGE_SIZE+1;
                 a["offset"]=ui.offset;
                 if (!ui.query.empty()) a["search"]=ui.query;
               }
               a["sort_field"]=!index && ui.by_date ? "timestamp_added" : "name";
               a["sort_direction"]=ui.descending && !(index && ui.by_date) ? "desc" : "asc";
               if (ui.favorites) a["favorite"]=true;
             }),player,ui.offset},true);
        break;
      }
      case Command::Play:
        if (!player.empty() && !ui.chosen_uri.empty())
          add({MaTask::Play, "player_queues/play_media", arguments([&](JsonObject a) {
            a["queue_id"] = player;
            a["media"] = ui.chosen_uri;
            a["option"] = ui.enqueue;
          }), player}, true);
        break;
      case Command::Control: {
        std::string command;
        if (ui.control_action == "media_previous_track") command = "previous";
        else if (ui.control_action == "media_next_track") command = "next";
        else if (ui.control_action == "media_play_pause") command = "play_pause";
        if (!command.empty() && !player.empty())
          add({MaTask::Control, "players/cmd/" + command, arguments([&](JsonObject a) {
            a["player_id"] = player;
          }), player}, true);
        break;
      }
      case Command::SwitchParty:
      case Command::Party: {
        const bool change=ui.command==Command::SwitchParty;
        if(change && (!ui.party_mismatch || player!=ui.party_target)) break;
        confirming_generation=-1;
        party_waiting=false;
        ++ui.party_generation;
        ui.party_target=player;
        ui.invite.clear();
        pending_url.clear();
        ui.party_mismatch=false;
        if(player.empty()) {ui.message="Select a speaker first."; break;}
        ui.message=change?"Checking both queues...":"Checking Party destination...";
        if(change) party_request(MaTask::PartyConfig,"config/providers",
            R"({"provider_domain":"party","include_values":true})");
        else check_party_queue();
        break;
      }
      default: break;
    }
  }

  static void filters(MaTask task, JsonDocument &filter) {
    if(task==MaTask::PartyConfig) {
      auto row=filter.add<JsonObject>();
      row["domain"]=row["instance_id"]=row["enabled"]=true;
      row["values"]["mode"]["value"]=true;
    } else if(task==MaTask::PartyTargetState || task==MaTask::PartyCurrentState || task==MaTask::PartyStoredState) {
      filter["queue_id"]=filter["state"]=true;
    } else if(task==MaTask::PartyQueue) {
      filter["queue_id"]=true;
    } else if (task == MaTask::IndexPage) {
      auto row=filter.add<JsonObject>();
      row["name"]=true;
    } else if (task == MaTask::Index) {
      auto row=filter.add<JsonObject>();
      row["letter"]=row["offset"]=true;
    } else if (task == MaTask::Inputs || task == MaTask::InputCheck) {
      auto row=filter.add<JsonObject>();
      row["name"]=row["id"]=row["passive"]=row["owner_player_id"]=true;
    } else if (task == MaTask::Players || task == MaTask::Verify) {
      JsonObject row = filter.add<JsonObject>();
      row["volume_level"]=row["group_volume"]=row["volume_muted"]=row["group_volume_muted"]=true;
      row["type"]=row["active_source"]=true;
      row["player_id"] = row["name"] = row["display_name"] = row["playback_state"] = true;
      auto src = row["source_list"].to<JsonArray>().add<JsonObject>();
      src["id"] = src["name"] = src["passive"] = src["owner_player_id"] = true;
      row["can_group_with"] = row["static_group_members"] = true;
      row["group_members"] = row["synced_to"] = row["active_group"] = true;
      row["available"] = row["enabled"] = row["hide_in_ui"] = true;
      row["current_media"]["title"] = row["current_media"]["artist"] = true;
    } else if (task == MaTask::QueueLookup || task == MaTask::Status || task==MaTask::ModeRead) {
      filter["queue_id"] = filter["items"] = filter["current_index"] = true;
      filter["shuffle_enabled"]=filter["repeat_mode"]=filter["is_dynamic"]=true;
      filter["autoplay_enabled"]=filter["dont_stop_the_music_enabled"]=true;
      filter["next_item"]["name"] = true;
    } else if (task == MaTask::Recent || task == MaTask::QueuePage || task == MaTask::Library) {
      JsonObject row = filter.add<JsonObject>();
      row["name"] = row["uri"] = true;
      row["media_item"]["name"] = true;
    } else filter.set(true);
  }

  bool failed(int status) {
    busy = false;
    authorization_header.clear();
    if(party_stale(active)) return false;
    if (active.task == MaTask::Verify) {
      candidate = {};
      ui.ma_pair_status = status == 401 || status == 403
          ? "Music Assistant rejected the session." : "Cannot reach the Music Assistant API.";
      ma_portal.close(ui.ma_pair_status);
      ui.ma_pair_pin.clear();
      return true;
    }
    if (active.task==MaTask::InputCheck) {
      ESP_LOGI("input_check","Discovery failed, status %d",status);
      return false;
    }
    if (status == 401) {
      forget("The Music Assistant session expired. Pair again.");
      return true;
    }
    bool selected = active.player == ui.entity();
    switch (active.task) {
      case MaTask::IndexPage:
      case MaTask::Index:
        ui.index_loading=false;
        ui.index_message="Index unavailable. Go back to search.";
        return ui.page==Page::Letters;
      case MaTask::Volume:
        ui.volume_dirty=false;
        ui.message="Volume change failed";
        players();
        return ui.page==Page::Playing || ui.page==Page::Mixer;
      case MaTask::Inputs:
        if (active.player!=ui.input_player || pending(MaTask::Inputs)) return false;
        return finish_inputs(true);
      case MaTask::Recent:
        if (selected && ui.page == Page::History) {
          ui.message = "History unavailable";
          return true;
        }
        return false;
      case MaTask::Group:
        ui.complete_group(status==403 ? "No permission to change this group" : "Group change failed. Check speakers.");
        players();
        return ui.page==Page::Group;
      case MaTask::Players:
        if (ui.group_check) ui.complete_group("Could not confirm group change");
        return ui.discovery_error() || ui.page==Page::Group;
      case MaTask::ModeRead:
      case MaTask::ModeWrite:
        jobs.erase(std::remove_if(jobs.begin(),jobs.end(),[](const auto &j){return j.task==MaTask::ModeWrite;}),jobs.end());
        if(!selected || ui.page!=Page::Playing) return false;
        ui.message="Mode unavailable for this queue.";
        request_queue(false);
        return true;
      case MaTask::TimerRead:
      case MaTask::TimerWrite:
        if(!selected || ui.page!=Page::PlaybackTimer) return false;
        ui.message="Timer unavailable in MA.";
        return true;
      case MaTask::Status: return selected && ui.update_next("Queue unavailable");
      case MaTask::QueueLookup:
      case MaTask::QueuePage:
        if (!selected) return false;
        ui.queue_loading = ui.queue_has_more = false;
        ui.queue_items.clear();
        ui.message = "Music Assistant queue unavailable";
        return ui.page == Page::Queue;
      case MaTask::Library:
        ui.loading = ui.library_has_more = false;
        ui.message = "Music Assistant library unavailable";
        return ui.page == Page::Library;
      case MaTask::PartyQueue:
      case MaTask::PartyPlayer:
      case MaTask::PartyConfig:
      case MaTask::PartyRecheck:
      case MaTask::PartyTargetState:
      case MaTask::PartyCurrentState:
      case MaTask::PartyStoredState:
      case MaTask::PartySave:
      case MaTask::PartyUrl:
        ui.invite.clear();
        if(status!=403 && (active.task==MaTask::PartyPlayer || active.task==MaTask::PartyUrl ||
            active.task==MaTask::PartyQueue) && retry_party_read()) return false;
        ESP_LOGI("party","%s failed (HTTP %d)",active.command.c_str(),status);
        ui.message=status==403?"Party access denied by MA.":
          active.task==MaTask::PartyUrl?"Check Party guest access in MA.":
          active.task==MaTask::PartySave?"MA could not save Party.":
          active.task==MaTask::PartyConfig?"Check the MA Party plugin.":
          active.task==MaTask::PartyCurrentState || active.task==MaTask::PartyStoredState?
              "Old Party queue unavailable.":
          active.task==MaTask::PartyTargetState || active.task==MaTask::PartyQueue?
              "Selected queue unavailable.":"Party destination unavailable.";
        return ui.page==Page::Party;
      case MaTask::Play:
      case MaTask::Control:
        if (active.command=="player_queues/resume" && selected) {
          ui.message="Could not resume. Check the queue.";
          return true;
        }
        if (!selected) return false;
        ui.message = "Music Assistant could not control this speaker";
        return true;
      default: return false;
    }
  }

  bool finish_inputs(bool error) {
    ui.inputs_loading=false;
    if (active.player!=ui.entity()) return false;
    if (ui.quick_input && ui.page==Page::Playing) {
      ui.quick_input=false;
      const std::string id=ui.preferred_input();
      for (auto &source:ui.all_inputs()) if (source.id==id) {
        ui.source_id=id;
        ui.command=Command::Source;
        ui.message="Switching to "+source.label();
        send_ui_command();
        return true;
      }
      ui.page=Page::Sources;
      ui.from_library=true;
      ui.message="Choose a default input below.";
      return true;
    }
    if (ui.page!=Page::Sources) return false;
    ui.message=error?"Some inputs unavailable. Tap Refresh.":"";
    return true;
  }

  bool handle(int status, const std::string &payload) {
    busy = false;
    authorization_header.clear();
    if(party_stale(active)) return false;
    if (status < 200 || status >= 300) return failed(status);
    if(active.task==MaTask::ModeWrite) {
      if(pending(MaTask::ModeWrite) || active.player!=ui.entity()) return false;
      ui.player().mode=active.offset;
      if(ui.message=="Updating mode...") ui.message.clear();
      request_queue(false);
      return ui.page==Page::Playing;
    }
    if(active.task==MaTask::TimerRead || active.task==MaTask::TimerWrite) {
      if(active.player!=ui.entity()) return false;
      const bool write=active.task==MaTask::TimerWrite;
      JsonDocument stamp;
      if(!(write && active.offset==0) && (deserializeJson(stamp,payload) ||
           (!stamp.is<double>() && !(stamp.isNull() && !write)))) return failed(0);
      auto &p=ui.player();
      auto expiry=stamp.as<uint32_t>();
      if(write && active.offset>0 && !expiry) return failed(0);
      bool changed=p.timer_expiry!=expiry;
      if(write || changed) {
        p.timer_preset=write?active.offset:0;
        p.timer_started=esphome::millis();
        p.timer_expiry=expiry;
      }
      if(write && ui.page==Page::PlaybackTimer) { ui.go(Page::Playing);return true; }
      return changed && (ui.page==Page::Playing || ui.page==Page::PlaybackTimer);
    }
    if(active.task==MaTask::PartySave) {
      // Saving can reload the provider. Never infer success from HTTP status.
      confirming_generation=ui.party_generation;
      party_attempt=0;
      retry_party_read();
      ui.message="Waiting for Music Assistant...";
      return true;
    }
    if (active.task==MaTask::Volume) {
      if (ui.message=="Volume change failed") ui.message.clear();
      return false;
    }
    if (active.task == MaTask::Group) {
      ui.group_check=true;
      ui.group_sent=esphome::millis();
      players();
      return ui.page==Page::Group;
    }
    if (active.task == MaTask::Play || active.task == MaTask::Control) {
      if (active.player != ui.entity()) return false;
      ui.message = active.command == "players/cmd/select_source" ? "Source selected" :
                   active.task == MaTask::Play ? "Sent to " + ui.player().label : "";
      players();
      if (ui.page == Page::Playing) request_queue(false);
      return true;
    }
    JsonDocument result, filter;
    filters(active.task, filter);
    if (deserializeJson(result, payload, DeserializationOption::Filter(filter))) return failed(0);
    switch (active.task) {
      case MaTask::IndexPage: {
        if (ui.page!=Page::Letters || active.command!=ui.collection()+"/library_items") {
          ui.index_loading=false;
          return false;
        }
        auto list=result.as<JsonArrayConst>();
        if (list.isNull()) return failed(0);
        int offset=active.offset;
        for(auto row:list) {
          const char *name=row["name"] | "";
          while(*name==' ') ++name;
          char c=*name;
          int i=c>='A' && c<='Z'?c-'A':c>='a' && c<='z'?c-'a':26;
          if(ui.letters[i]<0) ui.letters[i]=offset;
          ++offset;
        }
        if(list.size()==INDEX_BATCH) {
          index_page(offset);
          return false;
        }
        ui.index_loading=false;
        if(!offset) ui.index_message="No titles in this collection.";
        return true;
      }
      case MaTask::Index: {
        auto list=result.as<JsonArrayConst>();
        if (list.isNull()) return failed(0);
        ui.index_loading=false;
        for (auto row:list) {
          const char *key=row["letter"] | "";
          int i=*key=='#' ? 26 : *key-'A';
          if (i>=0 && i<27) ui.letters[i]=row["offset"] | -1;
        }
        if (!list.size()) ui.index_message="No indexed titles in this collection.";
        return ui.page==Page::Letters;
      }
      case MaTask::InputCheck: {
        auto list=result.as<JsonArrayConst>();
        if (list.isNull()) return failed(0);
        for (auto row:list) {
          const char *name=row["name"] | "Unnamed";
          auto owner=ui.owner_name(row["owner_player_id"] | "");
          ESP_LOGI("input_check","Source %.96s / %.96s (%s)",name,owner.c_str(),
                   (row["passive"] | false)?"passive":"selectable");
        }
        ESP_LOGI("input_check","Found %u live inputs",unsigned(list.size()));
        return false;
      }
      case MaTask::Inputs: {
        if (active.player!=ui.input_player) return false;
        auto list=result.as<JsonArrayConst>();
        if (list.isNull()) return failed(0);
        for (auto row:list) {
          std::string id=row["id"] | "";
          if (id.empty() || (row["passive"] | false)) continue;
          ui.add_input({id,row["name"] | id.c_str(),ui.owner_name(row["owner_player_id"] | "")});
        }
        if (pending(MaTask::Inputs)) return false;
        return finish_inputs(false);
      }
      case MaTask::Recent: {
        auto list = result.as<JsonArrayConst>();
        if (list.isNull()) return failed(0);
        for (auto &p : ui.players) if (p.entity == active.player) {
          p.history.clear();
          for (auto row : list) {
            if (p.history.size() == 6) break;
            p.history.emplace_back(row["name"] | "Untitled");
          }
          if (ui.page == Page::History && active.player == ui.entity()) {
            ui.message = p.history.empty() ? "No recent plays for this queue" : "";
            return true;
          }
          if (p.state!="playing" && !p.history.empty() && p.recent!=p.history.front()) {
            p.recent=p.history.front();
            return ui.page==Page::Speakers;
          }
          break;
        }
        return false;
      }
      case MaTask::Verify:
      case MaTask::Players: {
        auto list = result.as<JsonArrayConst>();
        if (list.isNull()) return failed(0);
        if (active.task == MaTask::Verify) {
          server = std::move(candidate.server);
          token = std::move(candidate.token);
          candidate = {};
          saved = {};
          std::copy(server.begin(), server.end(), saved.server);
          std::copy(token.begin(), token.end(), saved.token);
          preference.save(&saved);
          esphome::global_preferences->sync();
          ma_portal.close("Connected. Return to your Sticky.");
          ui.ma_pair_pin.clear();
          ui.ma_pair_status.clear();
          ui.selected = -1;
          ui.startup_pending=true;
          ui.page = Page::Speakers;
          ui.next.clear();
          ui.invite.clear();
          ui.players_loaded = false;
        }
        std::vector<MusicPlayer> roster;
        ui.player_names.clear();
        for (auto row : list) {
          const char *id = row["player_id"] | "";
          if (!*id) continue;
          const char *name = row["display_name"] | (row["name"] | id);
          // A hidden input owner can still identify a source without being a speaker row.
          ui.player_names.emplace_back(id,name);
          if (!(row["available"] | true) || !(row["enabled"] | true) || (row["hide_in_ui"] | false)) continue;
          roster.push_back({id, name, row["playback_state"] | "idle",
                            row["current_media"]["title"] | "", row["current_media"]["artist"] | ""});
        }
        for (auto row : list) {
          std::string id = row["player_id"] | "";
          for (auto &p : roster) if (p.entity == id) {
            p.active_source=row["active_source"] | "";
            p.virtual_group=std::string(row["type"] | "")=="group";
            p.volume=row["volume_level"] | -1;
            p.group_level=row["group_volume"] | -1;
            p.muted=row["volume_muted"] | false;
            p.group_muted=row["group_volume_muted"] | p.muted;
            for (auto src : row["source_list"].as<JsonArrayConst>()) {
              const char *sid = src["id"] | "";
              if (*sid && !(src["passive"] | false)) p.sources.push_back({sid,src["name"] | sid,ui.owner_name(src["owner_player_id"] | "")});
            }
            p.parent = row["active_group"] | (row["synced_to"] | "");
            if (p.parent.empty() || p.parent==id) p.parent = row["synced_to"] | "";
            auto ids = [&](const char *key, std::vector<std::string> &out) {
              for (auto v : row[key].as<JsonArrayConst>()) {
                const char *value=v | "";
                if (*value && value!=id) out.emplace_back(value);
              }
            };
            ids("group_members",p.members);
            ids("static_group_members",p.fixed);
            ids("can_group_with",p.compatible);
          }
        }
        const bool starting=ui.startup_pending;
        bool changed = ui.accept_players(std::move(roster));
        if(starting && !ui.startup_pending && ui.page==Page::Playing) request_queue(false);
        if (ui.page == Page::Speakers && !pending(MaTask::Recent)) {
          for (int i=ui.speaker_offset; i<ui.speaker_offset+ui.speaker_count && i<int(ui.speaker_rows.size()); ++i) {
            auto &p = ui.players[ui.speaker_rows[i]];
            uint32_t now = esphome::millis();
            if (p.state=="playing" || (p.checked && now-p.checked<300000)) continue;
            p.checked = now;
            history(p.entity,false);
          }
        }
        return changed;
      }
      case MaTask::ModeRead: return mode_snapshot(result,true);
      case MaTask::Status: {
        if(active.player!=ui.entity()) return false;
        const bool changed=mode_snapshot(result,false);
        return ui.update_next(result["next_item"]["name"] | "") || changed;
      }
      case MaTask::QueueLookup: {
        if (active.player != ui.entity() || ui.page != Page::Queue) return false;
        const char *queue = result["queue_id"] | "";
        if (!*queue) {
          ui.queue_loading = ui.queue_has_more = false;
          ui.queue_items.clear();
          ui.message = "No Music Assistant queue for this source";
          return true;
        }
        add({MaTask::QueuePage, "player_queues/items", arguments([&](JsonObject a) {
          a["queue_id"] = queue;
          a["limit"] = PAGE_SIZE + 1;
          a["offset"] = active.offset;
        }), active.player, active.offset}, true);
        return false;
      }
      case MaTask::QueuePage: {
        if (active.player != ui.entity() || ui.page != Page::Queue) return false;
        auto list = result.as<JsonArrayConst>();
        if (list.isNull()) return failed(0);
        ui.queue_items.clear();
        int n = 0;
        for (auto row : list) {
          if (n++ >= PAGE_SIZE) break;
          ui.queue_items.emplace_back(row["name"] | (row["media_item"]["name"] | "Untitled"));
        }
        ui.queue_has_more = list.size() > PAGE_SIZE;
        ui.queue_loading = false;
        return true;
      }
      case MaTask::Library: {
        auto list = result.as<JsonArrayConst>();
        if (list.isNull()) return failed(0);
        ui.items.clear();
        int n = 0;
        for (auto row : list) {
          if (n++ >= PAGE_SIZE) break;
          const char *uri = row["uri"] | "";
          if (*uri) {
            const char *name=row["name"] | "";
            ui.items.push_back({*name && strcmp(name,"[]")!=0 ? name : uri,uri});
          }
        }
        ui.library_has_more = list.size() > PAGE_SIZE;
        ui.loading = false;
        return ui.page == Page::Library;
      }
      case MaTask::PartyQueue:
        party_queue=result["queue_id"] | active.player.c_str();
        if(party_queue.empty()) return failed(0);
        party_request(MaTask::PartyPlayer,"party/player");
        return false;
      case MaTask::PartyPlayer: {
        std::string id=result.as<const char*>()?result.as<const char*>():"";
        if(id!=party_queue) {
          if(retry_party_read()) return false;
          pending_url.clear();
          ui.invite.clear();
          party_previous=id;
          ui.party_mismatch=true;
          ui.party_current=id.empty()?"No active destination":id;
          for(const auto &p:ui.players) if(p.entity==id) ui.party_current=p.label;
          return true;
        }
        if(pending_url.empty()) {
          party_request(MaTask::PartyUrl,"party/url");
          return false;
        }
        confirming_generation=-1;
        ui.set_invite(pending_url,ui.party_label(),5);
        pending_url.clear();
        ui.message.clear();
        return true;
      }
      case MaTask::PartyUrl: {
        const char *url=result.as<const char*>();
        if(!url || !*url || strlen(url)>1024) return failed(404);
        pending_url=url;
        party_request(MaTask::PartyPlayer,"party/player");
        return false;
      }
      case MaTask::PartyConfig: {
        std::string instance;
        for(auto row:result.as<JsonArrayConst>()) {
          if(row["domain"]!="party" || !(row["enabled"]|true)) continue;
          if(!instance.empty()) return failed(0);
          if(row["values"]["mode"]["value"]!="venue") {
            ui.message="Choose Venue mode in MA Party.";
            return true;
          }
          instance=row["instance_id"]|"";
        }
        if(instance.empty() || party_previous.empty()) return failed(0);
        party_instance=instance;
        party_request(MaTask::PartyRecheck,"party/player");
        return false;
      }
      case MaTask::PartyRecheck: {
        if(result.as<std::string>()!=party_previous) {
          ui.message="Party changed. Refresh to check.";
          return true;
        }
        party_checked_at=esphome::millis();
        party_request(MaTask::PartyTargetState,"player_queues/get_active_queue",
          arguments([&](JsonObject a){a["player_id"]=active.player;}));
        return false;
      }
      case MaTask::PartyTargetState:
      case MaTask::PartyCurrentState:
      case MaTask::PartyStoredState: {
        // A provider save can reload Party. Never request one on a live cast,
        // a paused session, a different group, or incomplete queue information.
        const bool target=active.task==MaTask::PartyTargetState;
        const auto &expected=target?party_queue:party_previous;
        if(esphome::millis()-party_checked_at>5000U) {
          ui.message="Queue check timed out.";
          return true;
        }
        // A member can now follow another group. Verify its audible queue
        // AND its own configured Party queue before changing anything.
        if(active.task==MaTask::PartyCurrentState && result["queue_id"]!=expected &&
           result["queue_id"].is<const char*>() && result["state"]=="idle") {
          check_stored_queue();
          return false;
        }
        if(result["queue_id"]!=expected || result["state"].isNull()) return failed(0);
        if(result["state"]!="idle") {
          ui.message=target?"Selected queue busy. No switch.":"Party queue busy. No switch.";
          return true;
        }
        if(target) {
          party_request(MaTask::PartyCurrentState,"player_queues/get_active_queue",
            arguments([&](JsonObject a){a["player_id"]=party_previous;}));
          return false;
        }
        party_request(MaTask::PartySave,"config/providers/save",arguments([&](JsonObject a) {
          a["provider_domain"]="party";
          a["instance_id"]=party_instance;
          // MA Party maps the configured player to its own queue, even
          // when it is synced. Save the verified group owner, not the child.
          a["values"]["player"]=party_queue;
        }));
        return false;
      }
      default: return false;
    }
  }
};

inline StickyMa sticky_ma;
