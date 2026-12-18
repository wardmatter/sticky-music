#pragma once

#include "sticky_setup.h"
#include "esphome/components/unicode/unicode.h"

#include <algorithm>
#include <functional>
#include <utility>
#include <string>
#include <cstring>
#include "esphome/components/json/json_util.h"
#include "esphome/components/display/display.h"
#include "esphome/core/hal.h"
#include <vector>

enum class Page { Playing, Library, Keyboard, Result, Party, Speakers, Queue, Connection, Settings, Buttons, Sources, History, Group, Letters, Mixer, PlaybackTimer, SleepOptions };
enum class Command { None, Discover, Queue, QueuePage, Browse, Play, Control, Source, History, Party, SwitchParty, Mode, TimerGet, TimerSet, Pair, Group, Letters, Inputs, Resume, Volume, Disconnect };

struct MusicPlayer {
  std::string entity, label, state, title, artist, group, recent;
  std::string active_source;
  int mode=0;
  int timer_preset=0;
  uint32_t timer_expiry=0, timer_started=0;
  int volume=-1, group_level=-1;
  bool muted=false, group_muted=false, virtual_group=false;
  std::string parent;
  std::vector<std::string> members, fixed, compatible;
  static bool contains(const std::vector<std::string> &ids, const std::string &id) {
    return std::find(ids.begin(), ids.end(), id) != ids.end();
  }
  struct Source {
    std::string id, name, owner;
    std::string label() const {return owner.empty() || owner==name ? name : name+" / "+owner;}
  };
  std::vector<Source> sources;
  std::vector<std::string> history;
  uint32_t checked = 0, last_seen = 0;
  std::string detail() const {
    std::string info = state == "playing" ? "Playing" : state == "paused" ? "Paused" : "Idle";
    if (!group.empty()) info += "  /  Group: " + group;
    if (state == "playing" || state == "paused") return title.empty() ? info : info + "  /  " + title;
    if (last_seen) info += "  /  Seen " + std::to_string((esphome::millis()-last_seen)/60000) + "m ago";
    return recent.empty() ? info : info + "  /  Last: " + recent;
  }
};

struct MusicUI {
  struct Item { std::string name, uri; };
  struct Target {
    int left, top, width, height;
    std::function<void()> activate;
    bool stable_while_refreshing;
    std::string label;
    bool slider=false;
  };
  std::vector<Target> targets;
  struct PressedButton {
    int x = 0, y = 0, view = -1;
    std::string label;
    uint32_t drawn_at = 0;
    bool active = false, drawn = false;
  } pressed_button;
  int battery = -1;
  bool external_power = false, charging = false;
  int drawn_view = -1;

  bool expire_button_feedback(bool screen_ready) {
    if (!screen_ready || !pressed_button.active || !pressed_button.drawn ||
        esphome::millis() - pressed_button.drawn_at < 1700) return false;
    pressed_button.active = false;
    return true;
  }
  bool setup_visible = false;
  bool sleeping = false, waking = false, deep_notice = false;
  uint32_t deep_drawn = 0;
  static constexpr const char *timeouts[]={"5 min","10 min","20 min","30 min","Never"};
  static constexpr unsigned minutes[]={5,10,20,30,0};
  uint8_t idle_index=2, timeout_index=3;
  bool editing_deep=false;
  esphome::ESPPreferenceObject idle_pref, timeout_pref;
  void set_timeout(uint8_t index) {
    if(index>=5) return;
    auto &value=editing_deep?timeout_index:idle_index;
    value=index;
    (editing_deep?timeout_pref:idle_pref).save(&value);
    esphome::global_preferences->sync();
  }
  bool elapsed(uint8_t index) const {
    return minutes[index] && esphome::millis()-activity >= minutes[index]*60000U;
  }
  bool deep_due() const { return sleeping && elapsed(timeout_index); }
  uint32_t activity = 0;
  struct Mapping { bool playback=false, tracks=false; } mapping;
  esphome::ESPPreferenceObject key_pref, source_pref;
  struct Defaults { char input[384]{}; } defaults;
  int source_offset=0, mixer_offset=0, slider_x=0;
  std::string source_id, volume_target, volume_action;
  int volume_value=0;
  unsigned power_count=0;
  uint32_t power_at=0;
  std::string power_player;
  void save_keys() {
    power_count=0;
    key_pref.save(&mapping);
    esphome::global_preferences->sync();
  }
  struct LastPlayer { char id[256]{}; } last_player;
  esphome::ESPPreferenceObject player_pref;
  bool startup_pending=true;
  void remember_player(const std::string &id) {
    if(id==last_player.id || id.size()>=sizeof(last_player.id)) return;
    last_player={};
    std::copy(id.begin(),id.end(),last_player.id);
    player_pref.save(&last_player);
    esphome::global_preferences->sync();
  }
  void init_keys() {
    player_pref=esphome::global_preferences->make_preference<LastPlayer>(0x7B881507U,true);
    player_pref.load(&last_player);
    last_player.id[sizeof(last_player.id)-1]=0;
    key_pref=esphome::global_preferences->make_preference<Mapping>(0x7B881503U,true);
    key_pref.load(&mapping);
    idle_pref=esphome::global_preferences->make_preference<uint8_t>(0x7B881505U,true);
    idle_pref.load(&idle_index);
    if(idle_index>=5) idle_index=2;
    timeout_pref=esphome::global_preferences->make_preference<uint8_t>(0x7B881506U,true);
    if(!timeout_pref.load(&timeout_index) || timeout_index>=5) {
      // The old timeout shared a key with the default input. Only migrate Never.
      uint8_t old=0;
      auto legacy=esphome::global_preferences->make_preference<uint8_t>(0x7B881504U,true);
      timeout_index=legacy.load(&old) && old==4 ? 4 : 3;
    }
    source_pref=esphome::global_preferences->make_preference<Defaults>(0x7B881504U,true);
    source_pref.load(&defaults);
    defaults.input[sizeof(defaults.input)-1]=0;
  }
  void save_input(const std::string &id) {
    if (id.size()>=sizeof(defaults.input)) {message="Input ID too long";return;}
    defaults={};
    std::copy(id.begin(),id.end(),defaults.input);
    source_pref.save(&defaults);
    esphome::global_preferences->sync();
    message="Default input saved";
  }
  void count_power() {
    if (!power_count) power_player=player().entity;
    power_at=esphome::millis();
    ++power_count;
  }
  bool finish_power(bool held) {
    if (!power_count || (power_count<3 && (held || esphome::millis()-power_at<305))) return false;
    unsigned n=power_count;
    power_count=0;
    if (!mapping.playback || sleeping || waking || selected<0 || power_player!=player().entity) return false;
    control_action=n==1?"media_play_pause":n==2?"media_next_track":"media_previous_track";
    command=Command::Control;
    return true;
  }
  bool idle_due() const {
    return !sleeping && (elapsed(idle_index) || elapsed(timeout_index));
  }
  unsigned wake_count = 0;
  uint32_t first_wake_tap = 0;
  bool wake_tap() {
    const auto now=esphome::millis();
    if (!wake_count || now-first_wake_tap>1500) {
      wake_count=0;
      first_wake_tap=now;
    }
    return ++wake_count==3;
  }
  void sleep(esphome::wifi::WiFiComponent &wifi) {
    wake_count=0;
    power_count=0;
    sleeping = true;
    waking = false;
    targets.clear();
    pressed_button.active = false;
    wifi.disable();
  }
  void wake(esphome::wifi::WiFiComponent &wifi) {
    activity = esphome::millis();
    deep_notice=false; deep_drawn=0;
    sleeping = false;
    waking = wifi.has_sta();
    wifi.clear_sta(); // Reload the stable provisioning slot on enable.
    wifi.enable();
  }
  bool show_password = false;
  bool touch_check = false, touch_changed = false;
  int marker_x = -1, marker_y = -1;

  void toggle_touch_check() {
    touch_check = !touch_check;
    marker_x = marker_y = -1;
    targets.clear();
    pressed_button.active = false;
  }
  std::string ma_pair_address, ma_pair_pin, ma_pair_status;
  int search_keys = 0;
  std::string search_draft;
  std::vector<MusicPlayer> players;
  bool players_loaded = false;
  bool players_error = false;
  static constexpr int speaker_count=6;
  int speaker_offset = 0, group_offset = 0;
  std::vector<int> speaker_rows;
  std::string group_target, group_member, group_notice;
  bool group_add = false, group_pending = false, group_check = false;
  uint32_t group_sent = 0;

  // Follow explicit links first. Some providers only list members on the leader.
  static void link_groups(std::vector<MusicPlayer> &roster) {
    for (auto &p : roster) if (p.parent==p.entity) p.parent.clear();
    for (auto &leader : roster) {
      if (leader.state != "playing") continue;
      for (auto &child : roster)
        if (child.entity != leader.entity && child.parent.empty() &&
            MusicPlayer::contains(leader.members, child.entity)) child.parent = leader.entity;
    }
    for (auto &leader : roster) {
      std::string names;
      for (auto &child : roster) {
        if (child.entity == leader.entity) continue;
        if (child.parent == leader.entity && !MusicPlayer::contains(leader.members, child.entity))
          leader.members.push_back(child.entity);
        if (!MusicPlayer::contains(leader.members, child.entity)) continue;
        if (!names.empty()) names += ", ";
        names += child.label;
      }
      if (!names.empty()) leader.group = names;
    }
  }

  int leader_index(int index) const {
    if (index < 0 || index >= int(players.size())) return -1;
    int root = index;
    for (size_t n=0; n<players.size(); ++n) {
      auto &parent = players[root].parent;
      if (parent.empty()) return root;
      auto it = std::find_if(players.begin(),players.end(),[&](const auto &p){return p.entity==parent;});
      if (it==players.end()) return root;
      root = int(it-players.begin());
    }
    return index; // Malformed cycle
  }

  enum class Membership { Hidden, Fixed, Remove, Add };
  Membership membership(const MusicPlayer &leader, const MusicPlayer &p) const {
    if (leader.entity == p.entity) return Membership::Hidden;
    if (MusicPlayer::contains(leader.fixed,p.entity)) return Membership::Fixed;
    if (MusicPlayer::contains(leader.members,p.entity)) return Membership::Remove;
    if (!p.parent.empty() || !p.group.empty()) return Membership::Hidden;
    return MusicPlayer::contains(leader.compatible,p.entity) ? Membership::Add : Membership::Hidden;
  }

  void complete_group(const std::string &notice) {
    group_pending = group_check = false;
    group_notice = notice;
  }
  int queue_offset = 0;
  std::vector<std::string> queue_items;
  bool queue_loading = false;
  bool queue_has_more = false, library_has_more = false;
  Page page = Page::Speakers;
  Command command = Command::None;
  int selected = -1, offset = 0;
  std::string queue_player;
  enum class Category { Tracks, Albums, Playlists, Radio };
  Category category = Category::Tracks;
  bool loading = false, favorites = false, by_date = false, descending = false;
  bool index_loading = false, from_library = false, inputs_loading = false;
  int letters[27]{};
  std::vector<MusicPlayer::Source> inputs;
  std::vector<std::pair<std::string,std::string>> player_names;
  std::string owner_name(const std::string &id) const {
    if (!id.empty()) for (const auto &p:player_names) if (p.first==id) return p.second;
    return {};
  }
  void add_input(MusicPlayer::Source entry) {
    for (auto &existing:inputs) if (existing.id==entry.id) {
      if (existing.owner.empty()) existing.owner=entry.owner;
      return;
    }
    inputs.push_back(std::move(entry));
  }
  std::string input_player, index_message;
  bool server_index() const { return category==Category::Tracks || category==Category::Albums; }
  std::string collection() const {
    static constexpr const char *paths[]={"tracks","albums","playlists","radios"};
    return std::string("music/")+paths[int(category)];
  }
  void sort_library(bool flip_direction) {
    if (loading) return;
    if (flip_direction) descending=!descending;
    else {by_date=!by_date; descending=by_date;}
    offset=0;
    browse();
  }
  bool quick_input=false;
  void open_inputs(bool library) {
    from_library=library;
    quick_input=!library;
    source_offset=0;
    if (library) go(Page::Sources);
    message="Finding inputs...";
    command=Command::Inputs;
    inputs_loading=true;
    inputs.clear();
    input_player=player().entity;
  }
  std::vector<MusicPlayer::Source> all_inputs() {
    auto result=input_player==player().entity ? inputs : std::vector<MusicPlayer::Source>{};
    for (auto &entry:player().sources) {
      if (entry.id==player().entity) continue;
      if (std::none_of(result.begin(),result.end(),[&](const auto &s){return s.id==entry.id;}))
        result.push_back(entry);
    }
    return result;
  }
  std::string preferred_input() {
    if (defaults.input[0]) return defaults.input;
    for (const auto &src:all_inputs()) {
      std::string name;
      for(unsigned char c:src.name) if (c!=' ' && c!='-') name+=char(std::tolower(c));
      if(name.find("linein")!=std::string::npos) return src.id;
    }
    return {};
  }
  static constexpr const char *mode_names[]={"Sequence","Shuffle","Repeat one","Repeat all","Infinite"};
  static constexpr int durations[]={15,30,45,60,120,0};
  static constexpr const char *duration_names[]={"15 minutes","30 minutes","45 minutes","1 hour","2 hours","Off"};
  int timer_choice=0;
  uint32_t epoch=0;
  int timer_remaining() {
    const auto &p=player();
    if(!p.timer_expiry) return 0;
    if(epoch>1600000000U) return p.timer_expiry>epoch ? int((p.timer_expiry-epoch+59)/60) : 0;
    if(!p.timer_preset) return -1;
    return std::max(0,p.timer_preset-int((esphome::millis()-p.timer_started)/60000U));
  }
  std::string timer_label() {
    int left=timer_remaining();
    return left<0?"Timer on":left?std::to_string(left)+" min left":"Off";
  }
  bool external_input() {
    return !player().active_source.empty() && player().active_source!=player().entity;
  }
  void switch_input() {
    if (inputs_loading) return;
    if (external_input()) {
      command=Command::Resume;
      message="Resuming Music Assistant...";
    } else open_inputs(false);
  }
  void queue_page() {
    go(Page::Queue);
    queue_offset=0;
    queue_items.clear();
    queue_loading=true;
    command=Command::QueuePage;
  }
  int volume_root() const {
    int i=leader_index(selected);
    return i>=0 && players[i].state=="playing" ? i : selected;
  }
  bool grouped(int i) const {
    return i>=0 && (players[i].virtual_group || !players[i].members.empty());
  }
  uint32_t volume_changed_at=0;
  bool volume_dirty=false;
  void volume_request(const std::string &action,int value=0,const std::string &member={}) {
    int root=volume_root();
    if (root<0) return;
    bool group=grouped(root);
    if (!member.empty() && member!=players[root].entity &&
        !MusicPlayer::contains(players[root].members,member)) return;
    volume_target=member.empty()?players[root].entity:member;
    volume_action=(member.empty() && group ? "group_volume" : "volume")+action;
    if (volume_action=="group_volume_set") volume_action="group_volume";
    volume_value=std::clamp(value,0,100);
    // Preview the requested level locally while MA processes the change.
    for (auto &p:players) if (p.entity==volume_target) {
      const bool overall=member.empty() && group;
      int &level=overall?p.group_level:p.volume;
      if (action=="_mute") (overall?p.group_muted:p.muted)=value!=0;
      else if (action=="_set") level=volume_value;
      else if (level>=0) {
        // Estimate MA's default nudge. A configured step wins on readback.
        const int step=level<10 || level>90 ? 1 : level<30 || level>70 ? 2 : 3;
        level=std::clamp(level+(action=="_up"?step:-step),0,100);
      }
      volume_changed_at=esphome::millis();
      volume_dirty=true;
      break;
    }
    command=Command::Volume;
  }
  void side_pair(int index) {
    if (mapping.tracks) {
      control_action=index==1?"media_previous_track":"media_next_track";
      command=Command::Control;
    } else volume_request(index==1?"_up":"_down");
  }
  void jump(int i) {
    if (i<0 || i>26 || letters[i]<0 || index_loading) return;
    offset=letters[i];
    query.clear();
    if (by_date) descending=false;
    by_date=false;
    browse();
  }
  std::vector<Item> items;
  std::string query, next, message, invite, party_speaker, chosen_uri, chosen_name;
  std::string enqueue, control_action;
  std::string party_target, party_current;
  bool party_mismatch=false;
  int party_generation=0;
  std::string party_label() {
    auto &p=player();
    return p.label+(p.group.empty()?"":" + "+p.group);
  }
  uint32_t invite_start = 0, invite_duration = 0;

  MusicPlayer &player() {
    static MusicPlayer empty;
    return selected >= 0 && selected < static_cast<int>(players.size()) ? players[selected] : empty;
  }

  bool discovery_error() {
    bool changed = !players_error;
    players_error = true;
    return changed && (page == Page::Speakers || page == Page::Group);
  }

  bool accept_players(std::vector<MusicPlayer> updated) {
    auto previous = player();
    link_groups(updated);
    const uint32_t snapshot_time = esphome::millis();
    for (auto &p : updated) {
      for (auto &old : players) if (old.entity == p.entity) {
        if (volume_dirty && old.entity==volume_target && snapshot_time-volume_changed_at<550) {
          p.volume=old.volume; p.group_level=old.group_level;
          p.muted=old.muted; p.group_muted=old.group_muted;
        }
        p.mode=old.mode;
        p.timer_preset=old.timer_preset;
        p.timer_started=old.timer_started;
        p.timer_expiry=old.timer_expiry;
        p.history = old.history;
        p.recent = old.recent;
        p.checked = old.checked;
        p.last_seen = old.last_seen;
        if (old.state == "playing" && p.state != "playing") p.checked = 0;
        break;
      }
      if (p.state == "playing") {
        p.last_seen = snapshot_time;
        if (!p.title.empty()) p.recent = p.title;
      }
    }
    std::stable_sort(updated.begin(), updated.end(), [](const auto &a, const auto &b) {
      if ((a.state == "playing") != (b.state == "playing")) return a.state == "playing";
      if (a.last_seen != b.last_seen) return a.last_seen > b.last_seen;
      return a.label < b.label;
    });
    int new_selection = -1;
    for (size_t i = 0; i < updated.size(); ++i)
      if (previous.entity == updated[i].entity) new_selection = i;
    bool changed = !players_loaded || players_error || updated.size() != players.size();
    if (!changed) {
      for (size_t i = 0; i < players.size(); ++i)
        if (players[i].entity != updated[i].entity || players[i].label != updated[i].label || players[i].detail() != updated[i].detail() ||
            players[i].parent != updated[i].parent || players[i].members != updated[i].members ||
            players[i].compatible != updated[i].compatible || players[i].fixed != updated[i].fixed) {
          changed = true;
          break;
        }
    }
    bool levels_changed=updated.size()!=players.size();
    for(size_t i=0;!levels_changed && i<updated.size();++i) {
      const auto &a=players[i], &b=updated[i];
      levels_changed=a.entity!=b.entity || a.volume!=b.volume || a.muted!=b.muted ||
        a.group_level!=b.group_level || a.group_muted!=b.group_muted || a.active_source!=b.active_source;
    }
    // Keep the visible row callbacks valid by resolving speaker IDs at tap time.
    players = std::move(updated);
    selected = new_selection;
    speaker_rows.clear();
    for (int i=0; i<int(players.size()); ++i) {
      int root = leader_index(i);
      if (root != i && players[root].state=="playing") {
        if (selected==i) { selected=root; next.clear(); }
      } else speaker_rows.push_back(i);
    }
    // Only the first usable roster may navigate. Polls must not steal focus.
    if (startup_pending && !speaker_rows.empty()) {
      startup_pending=false;
      selected=speaker_rows.front();
      for(int i=0;i<int(players.size());++i) if(players[i].entity==last_player.id) {
        int root=leader_index(i);
        selected=players[root].state=="playing"?root:i;
        break;
      }
      next.clear();
      if(page==Page::Speakers) go(Page::Playing);
      return true;
    }
    if (group_check) {
      auto target = std::find_if(players.begin(),players.end(),[&](const auto &p){return p.entity==group_target;});
      if (target == players.end()) complete_group("Group unavailable");
      else if (MusicPlayer::contains(target->members,group_member)==group_add)
        complete_group(group_add ? "Speaker added" : "Speaker removed");
      else if (esphome::millis()-group_sent >= 10000) complete_group("Change unconfirmed. Refresh to check.");
      if (!group_pending) changed=true;
    }
    players_loaded = true;
    players_error = false;
    speaker_offset = std::min(speaker_offset, speaker_rows.empty() ? 0 : (static_cast<int>(speaker_rows.size()) - 1) / speaker_count * speaker_count);
    if (!previous.entity.empty() && selected < 0 && page != Page::Settings && page != Page::Buttons && page != Page::Connection) {
      page = Page::Speakers;
      next.clear();
      return true;
    }
    if (page==Page::Party && (party_target!=entity() || previous.group!=player().group)) {
      ++party_generation;
      party_target=entity();
      invite.clear();
      party_mismatch=false;
      message="Speaker changed. Refresh Party.";
      return true;
    }
    const uint32_t minute = snapshot_time / 60000;
    static uint32_t displayed_minute = 0;
    bool refresh_time = minute != displayed_minute;
    displayed_minute = minute;
    if (refresh_time && page == Page::Speakers)
      for (const auto &p : players) if (p.last_seen && p.state == "idle") changed = true;
    if (page == Page::History && (previous.state != player().state ||
        (refresh_time && player().last_seen && player().state != "playing"))) return true;
    if ((page==Page::Mixer || page==Page::Playing) && levels_changed) return true;
    if (page==Page::Mixer && changed) return true;
    return ((page == Page::Speakers || page == Page::Group) && changed) ||
           (page == Page::Playing && (previous.entity != player().entity || previous.title != player().title ||
            previous.artist != player().artist || previous.group != player().group || previous.state != player().state));
  }
  const char *entity() { return player().entity.c_str(); }

  void set_invite(const std::string &url, const std::string &speaker, int minutes) {
    invite = url.size() <= 1024 && minutes > 0 &&
                     (url.rfind("https://", 0) == 0 || url.rfind("http://", 0) == 0)
                 ? url : "";
    party_speaker = speaker;
    invite_start = esphome::millis();
    invite_duration = uint32_t(std::clamp(minutes, 0, 10080)) * 60000;
  }

  bool expire_invite() {
    if (invite.empty() || esphome::millis() - invite_start < invite_duration) return false;
    invite.clear();
    return page == Page::Party;
  }

  bool update_next(const char *value) {
    if (next == value) return false;
    next = value;
    return page == Page::Playing;
  }

  void browse() {
    page = Page::Library;
    items.clear();
    loading = true;
    message.clear();
    command = Command::Browse;
  }

  bool tap(int x, int y, bool wifi_connected, bool screen_ready, int release_x=-1, int last_x=-1) {
    command = Command::None;
    if (touch_check) {
      if (!screen_ready) return false;
      marker_x = x;
      marker_y = y;
      return true;
    }
    if (setup_visible != (!wifi_connected || setup_ui.changing)) return false;
    for (const auto &target : targets) {
      if (x < target.left || y < target.top ||
          x >= target.left + target.width || y >= target.top + target.height) continue;
      if (!screen_ready && !target.stable_while_refreshing) return false;
      if (release_x>=0 && !target.slider) return false;
      if (target.slider) {
        if (drawn_view!=int(page)) return false;
        slider_x=release_x>=0 ? release_x : x;
        target.activate();
        return command==Command::Volume;
      }
      const bool stable = target.stable_while_refreshing;
      pressed_button = {target.left, target.top, drawn_view, target.label, 0, true, false};
      auto action = target.activate;
      if (!stable) targets.clear();
      action();
      return true;
    }
    return false;
  }

  void select_speaker(const std::string &entity_id) {
    auto match = std::find_if(players.begin(), players.end(), [&](const MusicPlayer &p) {
      return p.entity == entity_id;
    });
    if (match == players.end()) return;
    selected = match - players.begin();
    remember_player(entity_id);
    next.clear();
    message.clear();
    page = Page::Playing;
    command = Command::Queue;
  }

  void go(Page destination) {
    message.clear();
    if (page == Page::Queue && destination != Page::Queue) queue_loading = false;
    if(page==Page::Party || destination==Page::Party) {
      ++party_generation;
      invite.clear();
      party_mismatch=false;
    }
    page = destination;
    if (destination == Page::Speakers) command = Command::Discover;
    if (destination == Page::Playing) command = Command::Queue;
    if (destination == Page::Party) command = Command::Party;
    if (destination == Page::Library && items.empty() && !loading) browse();
  }

  template<class Display, class Font, class QR>
  void draw(Display &d, Font *small, Font *large, QR *qr, QR *pair_qr, bool connected,
            esphome::wifi::WiFiComponent &wifi, Font *mono = nullptr, Font *primary = nullptr, Font *hero = nullptr) {
    if (!primary) primary=small;
    if (!mono) mono=small;
    using esphome::Color;
    using esphome::display::TextAlign;
    const Color black = Color::BLACK, white = Color::WHITE;
    const int width = d.get_width();
    const int height = d.get_height();
    targets.clear();
    d.fill(white);
    // Finish every view, including setup and sleep, with one unbroken frame.
    struct Frame {
      Display &panel;
      int w,h;
      ~Frame() {
        for(int i=0;i<4;++i) panel.rectangle(i,i,w-2*i,h-2*i,Color::BLACK);
      }
    } frame{d,width,height};
    auto tab_rule=[&](int y) {
      d.filled_rectangle(4,y-3,width-8,3,white);
      d.filled_rectangle(0,y,width,3,black);
    };
    setup_visible = !wifi.is_connected() || setup_ui.changing;
    drawn_view = touch_check ? 90 : setup_visible
        ? (setup_ui.connecting ? 91 : !setup_ui.editing ? 92
            : (setup_ui.entering_ssid ? 100 : 110) + setup_ui.key_mode)
        : !connected ? 93 : page == Page::Keyboard ? 120 + search_keys : int(page);
    if (pressed_button.view != drawn_view) pressed_button.active = false;

    auto fit = [&](std::string label, Font *font, int available) {
      int left, top, measured, baseline;
      auto length = [&](const std::string &s) {
        d.get_text_bounds(0, 0, s.c_str(), font, TextAlign::TOP_LEFT, &left, &top, &measured, &baseline);
        return measured;
      };
      if (length(label) <= available) return label;
      while (!label.empty() && length(label + "...") > available) {
        size_t end = label.size() - 1;
        while (end && (static_cast<uint8_t>(label[end]) & 0xc0) == 0x80) --end;
        label.resize(end);
      }
      return label + "...";
    };
    // Center by the actual ink bounds, including descenders and CJK glyphs.
    auto bounds = [](Font *font, const std::string &label) {
      int top=1000, bottom=0;
      const char *ptr=label.c_str();
      while (*ptr) {
        size_t length=0;
        auto code=esphome::unicode::extract_unicode_codepoint(ptr,&length);
        if (!length) break;
        ptr+=length;
        if (auto *g=font->find_glyph(code); g && g->height) {
          top=std::min(top,g->offset_y);
          bottom=std::max(bottom,g->offset_y+g->height);
        }
      }
      return std::pair<int,int>{bottom?top:0,bottom?bottom-top:0};
    };
    auto primary_text = [&](int x, int y, const std::string &value, int room = 432) {
      auto shown = fit(value, primary, room);
      d.print(x, y, primary, black, TextAlign::TOP_LEFT, shown.c_str());
    };
    auto text = [&](int x, int y, const std::string &value, bool big = false, int room = 432) {
      // The 22px bold face includes CJK. Keep the title weight for mixed scripts.
      if (big && std::any_of(value.begin(), value.end(), [](unsigned char c){return c>=0xE3;})) {
        primary_text(x,y,value,room);
        return;
      }
      auto *font = big ? large : small;
      auto shown = fit(value, font, room);
      d.print(x, y, font, black, TextAlign::TOP_LEFT, shown.c_str());
    };
    // One-bit texture, with clear space behind text to protect fine strokes.
    auto stipple = [&](int x,int y,int w,int h) {
      for(int j=y+2;j<y+h;j+=4)
        for(int i=x+2;i<x+w;i+=4) d.horizontal_line(i,j,1,black);
    };
    auto caps = [](std::string value) {
      for (auto &c:value) if(c>='a' && c<='z') c-=32;
      return value;
    };
    enum class Detail { None, Wifi, Account, Arrow, Moon, Search, Chevron };
    auto button = [&](int x, int y, int w, int h, std::string label,
                      std::function<void()> activate, bool solid = false, bool left = false,
                      bool stable_while_refreshing = false, Detail detail=Detail::None) {
      const bool pressed = pressed_button.active && pressed_button.x == x &&
                           pressed_button.y == y && pressed_button.label == label;
      if (pressed && !pressed_button.drawn) {
        pressed_button.drawn = true;
        pressed_button.drawn_at = esphome::millis();
      }
      if (activate)
        targets.push_back({x, y, w, h, std::move(activate), stable_while_refreshing, label});
      const bool dark = solid != pressed;
      d.filled_rectangle(x,y,w,h,dark?black:white);
      if (!dark) {
        // Each seam belongs to the first cell rendered, in either draw order.
        bool l=true,r=true,t=true,b=true;
        for (const auto &prev:targets) {
          if (prev.slider) continue;
          if (prev.top==y && prev.height==h) {
            if (prev.left+prev.width==x) l=false;
            if (prev.left==x+w) r=false;
          }
          if (prev.left==x && prev.width==w) {
            if (prev.top+prev.height==y) t=false;
            if (prev.top==y+h) b=false;
          }
        }
        const int stroke=w==42 || w==84?2:3;
        if(l) d.filled_rectangle(x,y,stroke,h,black);
        if(r) d.filled_rectangle(x+w-stroke,y,stroke,h,black);
        if(t && detail!=Detail::Search) d.filled_rectangle(x,y,w,stroke,black);
        if(b) d.filled_rectangle(x,y+h-stroke,w,stroke,black);
      }
      const auto ink = dark ? white : black;
      const auto paper = dark ? black : white;
      const int cx = x + w/2, cy = y + h/2;
      if (label.size() == 3 && !left && label[0] == '@' && label[1] == '@') {
        auto rect = [&](int a,int b,int c,int e) { d.filled_rectangle(cx+a,cy+b,c,e,ink); };
        // One-bit masks from the reviewed SVGs. Music Assistant mark from
        // https://github.com/music-assistant/frontend/blob/main/public/favicon.svg
        auto mask = [&](const uint8_t *bits,int w,int h) {
          for(int i=0;i<w*h;++i)
            if(bits[i/8] & (128>>(i%8))) rect(i%w-w/2,i/w-h/2,1,1);
        };
        switch(label[2]) {
          case 'j': { // grid
            static constexpr uint8_t pixels[]={249,243,255,62,127,231,207,252,249,255,159,62,0,0,0,0,7,207,159,249,243,255,62,127,231,207,252,249,240,0,0,0,0,62,124,7,207,128,249,240,31,62,3,231,192,0};
            mask(pixels,19,19);break;
          }
          case 't': { // note
            static constexpr uint8_t pixels[]={0,3,240,15,255,3,255,240,63,3,3,0,48,48,3,3,0,48,48,3,3,0,48,48,3,3,3,240,48,127,63,14,119,240,199,231,12,60,112,231,195,7,238,112,60,126,0,3,192,0};
            mask(pixels,20,20);break;
          }
          case 'a': { // disc
            static constexpr uint8_t pixels[]={0,252,0,15,252,0,255,252,7,128,120,60,0,240,224,1,199,0,3,152,30,6,224,252,31,135,248,126,28,225,248,115,135,225,254,31,131,240,118,7,129,156,0,14,56,0,112,240,3,193,224,30,3,255,240,3,255,0,3,240,0};
            mask(pixels,22,22);break;
          }
          case 'v': { // list
            static constexpr uint8_t pixels[]={255,255,255,192,0,0,0,0,0,3,255,255,255,0,0,0,0,0,0,15,255,255,252};
            mask(pixels,13,14);break;
          }
          case 'r': { // radio
            static constexpr uint8_t pixels[]={0,12,0,1,192,0,124,0,31,0,7,192,15,255,255,255,255,252,0,3,192,0,60,0,3,192,0,60,1,227,192,30,60,0,3,192,0,60,0,3,192,0,63,255,255,255,255,240};
            mask(pixels,20,19);break;
          }
          case 'c': { // disc
            static constexpr uint8_t pixels[]={0,252,0,15,252,0,255,252,7,128,120,60,0,240,224,1,199,0,3,152,30,6,224,252,31,135,248,126,28,225,248,115,135,225,254,31,131,240,118,7,129,156,0,14,56,0,112,240,3,193,224,30,3,255,240,3,255,0,3,240,0};
            mask(pixels,22,22);break;
          }
          case '<': { // back
            static constexpr uint8_t pixels[]={0,192,0,120,0,62,0,31,0,15,128,7,192,3,224,1,255,255,255,255,255,255,247,255,252,248,0,31,0,3,224,0,124,0,15,128,1,224,0,48,0};
            mask(pixels,18,18);break;
          }
          case '0': {
            static constexpr uint8_t pixels[]={0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,63,255,252,0,63,255,252,0,31,255,248,0,0,0,0,0,0,0,4,0,0,0,6,0,0,0,7,128,0,0,7,192,0,0,7,240,63,255,231,248,63,255,231,248,31,255,199,240,0,0,7,192,0,0,7,128,0,0,6,0,0,0,4,0,0,0,0,0,0,0,0,0,63,255,252,0,63,255,252,0,31,255,248,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
            mask(pixels,32,32);break;
          }
          case '1': {
            static constexpr uint8_t pixels[]={0,0,0,0,0,0,1,128,0,0,3,192,0,0,3,224,0,0,1,240,0,0,0,248,127,224,7,252,127,240,15,252,63,248,31,248,0,60,61,240,0,28,123,224,0,14,243,192,0,8,225,128,0,1,224,0,0,1,192,0,0,3,192,0,0,7,128,0,0,7,0,0,0,15,0,0,0,14,17,128,0,30,115,192,0,60,59,224,0,120,61,240,1,240,31,248,127,224,15,252,127,192,7,252,62,0,0,248,0,0,1,240,0,0,3,224,0,0,3,192,0,0,1,128,0,0,0,0};
            mask(pixels,32,32);break;
          }
          case '2': {
            static constexpr uint8_t pixels[]={0,0,12,0,0,0,30,0,0,0,31,0,0,0,15,128,0,0,7,192,7,255,255,224,15,255,255,224,31,255,255,192,28,0,15,128,28,0,31,0,28,1,222,0,60,3,204,0,60,15,192,0,60,7,192,0,24,4,192,0,0,0,192,0,0,0,192,0,0,0,192,0,0,0,192,60,0,0,192,60,0,55,248,60,0,127,248,56,0,248,0,56,1,240,0,56,3,224,0,248,7,255,255,240,7,255,255,224,3,255,255,0,1,240,0,0,0,248,0,0,0,120,0,0,0,48,0,0};
            mask(pixels,32,32);break;
          }
          case '3': {
            static constexpr uint8_t pixels[]={0,0,0,0,0,0,12,0,0,0,30,0,0,0,31,0,0,0,15,128,0,0,7,192,7,255,255,224,15,255,255,224,31,255,255,192,28,0,15,128,28,0,31,0,28,0,30,0,60,0,12,0,60,0,0,0,60,0,0,0,60,0,0,60,60,0,0,60,24,0,0,60,0,0,0,60,0,48,0,60,0,120,0,56,0,248,0,56,1,240,0,56,3,224,0,248,7,255,255,240,7,255,255,224,3,255,255,0,1,240,0,0,0,248,0,0,0,120,0,0,0,48,0,0,0,0,0,0};
            mask(pixels,32,32);break;
          }
          case '4': {
            static constexpr uint8_t pixels[]={0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,3,0,0,192,31,224,3,248,63,240,15,252,127,248,31,254,248,124,62,31,240,30,124,15,224,31,248,7,224,15,240,7,224,7,224,7,224,3,224,7,224,7,192,7,224,7,224,7,224,15,240,7,224,31,248,7,240,62,120,15,248,124,62,31,127,248,31,254,63,240,15,252,31,192,7,248,7,0,1,224,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
            mask(pixels,32,32);break;
          }
          case 'T': {
            static constexpr uint8_t pixels[]={0,0,0,0,0,31,248,0,0,31,248,0,0,15,240,0,0,3,192,0,0,3,192,48,0,31,248,120,0,127,254,248,0,255,255,240,1,240,15,224,3,192,3,192,7,131,193,224,7,3,192,224,15,3,192,240,14,3,192,112,14,3,192,112,14,3,192,112,30,3,192,120,30,1,224,120,14,1,240,112,14,0,124,112,14,0,60,112,15,0,24,240,7,0,1,224,7,128,1,224,3,192,3,192,1,240,15,128,0,255,255,0,0,127,254,0,0,31,248,0,0,1,128,0,0,0,0,0};
            mask(pixels,32,32);break;
          }
          case 'o': {
            static constexpr uint8_t pixels[]={0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,28,1,128,0,62,3,192,0,126,3,192,0,254,1,224,1,254,48,240,3,254,120,112,63,222,120,120,127,158,60,56,126,30,28,56,120,30,30,56,120,30,14,60,120,30,14,60,120,30,14,56,120,30,28,56,127,158,60,56,63,222,120,120,31,254,120,240,1,254,48,240,0,254,1,224,0,126,3,192,0,62,3,192,0,28,1,128,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
            mask(pixels,32,32);break;
          }
          case 'w': {
            static constexpr uint8_t pixels[]={0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,7,131,193,224,7,131,193,224,7,131,193,224,7,131,193,224,7,131,193,224,7,131,193,224,7,131,193,224,63,243,193,224,63,243,193,224,31,227,207,252,7,131,207,252,7,131,199,248,7,131,193,224,7,131,193,224,7,131,193,224,7,131,193,224,7,159,249,224,7,159,249,224,7,143,241,224,7,131,193,224,7,131,193,224,7,131,193,224,7,131,193,224,7,131,193,224,3,1,128,192,0,0,0,0,0,0,0,0,0,0,0,0};
            mask(pixels,32,32);break;
          }
          case 'x': {
            static constexpr uint8_t pixels[]={0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,28,0,0,0,62,0,0,0,126,0,0,0,254,0,0,1,254,0,0,3,254,48,48,63,222,120,120,127,158,124,248,126,30,63,240,120,30,31,224,120,30,15,192,120,30,15,192,120,30,31,224,120,30,63,240,127,158,124,248,63,222,120,120,31,254,48,48,1,254,0,0,0,254,0,0,0,126,0,0,0,62,0,0,0,28,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
            mask(pixels,32,32);break;
          }
          case 'M': { // ma
            static constexpr uint8_t pixels[]={0,3,192,0,0,7,224,0,0,15,240,0,0,31,248,0,0,63,252,0,0,127,254,0,0,255,255,0,1,255,255,128,3,255,255,192,7,255,255,224,15,255,255,240,31,255,255,248,63,255,255,252,127,255,255,252,127,255,255,254,127,255,255,254,243,187,246,127,243,59,230,127,243,59,230,63,243,59,239,63,243,59,207,63,243,59,207,31,243,59,223,159,243,59,159,159,243,59,159,143,243,59,191,207,255,255,255,255,255,255,255,255,127,255,255,255,127,255,255,254};
            mask(pixels,32,30);break;
          }
          case 'p': { // play
            static constexpr uint8_t pixels[]={192,0,14,0,0,248,0,15,224,0,255,0,15,252,0,255,240,15,255,128,255,254,15,255,240,255,255,207,255,255,255,255,239,255,252,255,255,15,255,192,255,248,15,254,0,255,192,15,240,0,252,0,15,128,0,224,0,8,0,0};
            mask(pixels,20,24);break;
          }
          case 'h': { // pause
            static constexpr uint8_t pixels[]={254,31,255,135,255,225,255,248,127,254,31,255,135,255,225,255,248,127,254,31,255,135,255,225,255,248,127,254,31,255,135,255,225,255,248,127,254,31,255,135,255,225,255,248,127,254,31,255,135,255,225,255,248,127};
            mask(pixels,18,24);break;
          }
          case 'n': { // next
            static constexpr uint8_t pixels[]={0,3,240,0,255,0,63,224,15,254,3,255,192,255,252,63,255,143,255,243,255,252,255,254,63,254,15,255,3,255,128,255,128,63,192,15,192,3,192,0,240};
            mask(pixels,18,18);break;
          }
          case 'b': { // prev
            static constexpr uint8_t pixels[]={240,0,60,0,63,0,63,192,31,240,31,252,15,255,7,255,199,255,243,255,252,255,255,31,255,195,255,240,63,252,7,255,0,127,192,15,240,0,252,0,0};
            mask(pixels,18,18);break;
          }
          case 'm': { // navPlay
            static constexpr uint8_t pixels[]={0,60,0,0,60,0,0,60,0,3,60,0,7,188,0,7,189,224,7,189,224,7,189,224,103,189,230,247,189,239,247,189,239,247,189,239,247,189,239,103,189,230,7,189,224,7,189,224,7,189,224,7,188,0,3,60,0,0,60,0,0,60,0,0,60,0};
            mask(pixels,24,22);break;
          }
          case 'l': { // navLib
            static constexpr uint8_t pixels[]={225,220,3,199,112,15,29,192,60,119,7,241,220,31,199,112,127,29,193,252,115,135,241,206,31,199,56,127,28,225,252,115,135,241,206,31,199,56,127,28,113,252,113,199,241,199,29,199,28,112};
            mask(pixels,22,18);break;
          }
          case 'q': { // navParty
            static constexpr uint8_t pixels[]={255,243,255,255,252,255,255,255,63,255,129,206,7,224,115,129,248,28,224,126,7,56,31,129,206,7,224,115,129,255,252,255,255,255,63,255,255,207,255,0,0,0,0,0,0,15,255,63,131,255,207,224,255,243,248,56,28,254,14,7,63,131,129,207,255,224,115,255,248,28,7,254,7,1,255,255,192,127,255,240,31,255,252,7,224};
            mask(pixels,26,26);break;
          }
          case 's': { // navSpk
            static constexpr uint8_t pixels[]={63,255,199,255,254,255,255,254,0,7,224,96,126,15,7,225,248,126,31,135,225,248,126,15,7,224,0,126,31,135,227,252,126,127,231,231,14,126,224,119,238,7,126,224,119,231,14,126,127,231,227,252,126,31,135,224,0,126,0,7,224,0,127,255,255,127,255,227,255,252};
            mask(pixels,20,28);break;
          }
          case 'g': { // navSet
            static constexpr uint8_t pixels[]={6,0,1,248,0,31,192,15,255,255,255,255,255,255,255,63,192,1,252,0,15,0,0,0,0,0,0,0,0,0,0,0,0,0,240,0,63,128,3,252,255,255,255,255,255,255,255,240,3,248,0,31,128,0,96};
            mask(pixels,20,22);break;
          }
          case 'u': case 'd':
            for(int sign:{-1,1}) {
              int weight=((sign<0)==(label[2]=='u'))?3:1;
              rect(sign*7-weight/2,-8,weight,17);
              d.filled_triangle(cx+sign*7-5,cy+sign*3,cx+sign*7+5,cy+sign*3,cx+sign*7,cy+sign*10,ink);
            }
            break;
        }
        return;
      }
      if(detail==Detail::Search && !dark) {
        stipple(4,y,width-8,h-4);
        d.filled_rectangle(10,y+7,width-20,h-14,white);
      }
      auto *face = left || (solid && w>156) || (w<=48 && label.size()==1) ? primary : small;
      const bool metadata=detail==Detail::Wifi || detail==Detail::Account;
      int reserve=metadata?232:detail!=Detail::None?64:w<=48?6:20;
      label = fit(std::move(label),face,w-reserve);
      auto [ink_top,ink_height]=bounds(face,label);
      const int center_y=y+(h-ink_height)/2-ink_top+face->get_height()/2;
      d.print(left ? x + 16 : x + w / 2, center_y, face, dark ? white : black,
              left ? TextAlign::CENTER_LEFT : TextAlign::CENTER, label.c_str());
      if (detail!=Detail::None) {
        int right=x+w-32;
        if (metadata) {
          auto value=detail==Detail::Wifi?std::string(wifi.get_sta().get_ssid().c_str()):std::string(connected?"Connected":"Sign in");
          d.print(x+w-16,cy,small,ink,TextAlign::CENTER_RIGHT,fit(value,small,206).c_str());
        } else if(detail==Detail::Moon) {
          d.filled_circle(right,cy,11,ink);
          d.filled_circle(right+5,cy-4,10,paper);
        } else if (detail==Detail::Search) {
          d.filled_circle(right-3,cy-3,8,ink);
          d.filled_circle(right-3,cy-3,5,paper);
          for(int k=2;k<10;++k) d.filled_rectangle(right+k-1,cy+k-1,3,3,ink);
        } else {
          if(detail==Detail::Arrow) d.filled_rectangle(right-10,cy-1,19,3,ink);
          for(int k=-7;k<=7;k++) d.filled_rectangle(right+8-std::abs(k),cy+k-1,3,3,ink);
        }
      }
    };
    // The ten independent cells share their gaps. A horizontal swipe selects
    // the cell under the release point, while a tap uses the initial contact.
    auto presets = [&](int x,int y,int w,int value,std::string member) {
      if(value<0) {text(x,y+14,"Volume unavailable",false,w);return;}
      for(int i=0;i<10;++i) {
        int start=x+i*w/10, end=x+(i+1)*w/10;
        int size=w==436?40:32;
        int left=x+(w-size)*i/9, top=y+(60-size)/2;
        if(value>=10*i+5) d.filled_rectangle(left,top,size,size,black);
        else for(int j=0;j<3;++j) d.rectangle(left+j,top+j,size-2*j,size-2*j,black);
        targets.push_back({start,y,end-start,60,[this,x,w,member]{
          int point=std::clamp(slider_x-x,0,w-1);
          int step=((point+1)*10+w-1)/w;
          volume_request("_set",step*10,member);
        },true,std::to_string((i+1)*10)+"%",true});
      }
    };
    auto gauge = [&] {
      d.rectangle(428, 30, 33, 20, white);
      d.rectangle(429, 31, 31, 18, white);
      d.filled_rectangle(461, 36, 3, 8, white);
      if (charging) {
        // Black lightning bolt on a solid field stays readable at any charge level.
        d.filled_rectangle(430, 32, 29, 16, white);
        constexpr int left[]  = {46,45,44,43,42,41,40,39,44,44,43,43,42,42};
        constexpr int right[] = {48,48,47,47,46,46,50,49,48,47,46,45,44,43};
        for (int row = 0; row < 14; ++row)
          d.horizontal_line(400 + left[row], 33 + row, right[row] - left[row] + 1, black);
      } else if (battery > 0) {
        d.filled_rectangle(432, 34, (25 * battery + 99) / 100, 12, white);
      }
      if (battery >= 0)
        d.printf(422, 40, mono, white, TextAlign::CENTER_RIGHT, "%d%%", battery);
      else
        d.print(422, 40, mono, white, TextAlign::CENTER_RIGHT, "?");
    };
    auto header = [&](const char *title, std::function<void()> back = {}) {
      d.filled_rectangle(0,0,width,72,black);
      int x=back?68:20;
      if(back) {
        button(0,0,64,72,"@@<",std::move(back),true);

      }
      auto label=caps(title);
      auto *face=fit(label,large,366-x)==label?large:primary;
      d.print(x,36,face,white,TextAlign::CENTER_LEFT,fit(label,face,366-x).c_str());
      gauge();

    };
    auto nav = [&] {
      const int y=height-80;
      if(selected>=0) {
        button(0,y,96,80,"@@m",[this]{go(Page::Playing);},page==Page::Playing || page==Page::PlaybackTimer || page==Page::Group || page==Page::Queue || page==Page::History || page==Page::Mixer);
        button(96,y,96,80,"@@l",[this]{go(Page::Library);},page==Page::Library || page==Page::Result || page==Page::Sources || page==Page::Letters || page==Page::Keyboard);
      } else stipple(0,y,192,80);
      button(192,y,96,80,"@@q",[this]{go(Page::Party);},page==Page::Party);
      button(288,y,96,80,"@@s",[this]{go(Page::Speakers);},page==Page::Speakers);
      button(384,y,96,80,"@@g",[this]{page=Page::Settings;},page==Page::Settings || page==Page::Buttons || page==Page::SleepOptions);
      // Close the perimeter even where slots are unavailable.
      d.filled_rectangle(0,y,width,3,black);
      d.filled_rectangle(0,height-3,width,3,black);
      if(selected<0) d.filled_rectangle(95,y,3,80,black);
    };
    auto queue_tabs = [&] {
      header("Queue",[this]{go(Page::Playing);});
      button(0,72,240,64,"Up next",[this]{queue_page();},page==Page::Queue);
      button(240,72,240,64,"Recent plays",[this]{
        go(Page::History);command=Command::History;message="Loading history...";
      },page==Page::History);
      tab_rule(72);
    };
    auto pair = [&](int y, std::string a, std::function<void()> first,
                    std::string b, std::function<void()> second) {
      if (!setup_visible) {
        d.filled_rectangle(0,634,width,3,black);
        if(first) button(20,650,190,52,std::move(a),std::move(first));
        if(second) button(248,650,212,52,std::move(b),std::move(second));
        return;
      }
      const bool both=first && second;
      if (first) button(0, y, both ? 240 : 480, 78, std::move(a), std::move(first));
      if (second) button(both ? 240 : 0, y, both ? 240 : 480, 78, std::move(b), std::move(second));
    };
    auto keyboard = [&](std::string &value, size_t limit, int &mode, const char *submit,
                        std::function<void()> done, std::function<void()> toggle = {}) {
      static constexpr const char *keysets[3][4] = {
        {"qwertyuiop", "asdfghjkl", "zxcvbnm", "1234567890"},
        {"QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM", "1234567890"},
        {"!@#$%^&*()", "-_=+[]{}<>", "\\|;:'\",.?/", "`~/0123456"}
      };
      auto *input = &value;
      auto *key_mode = &mode;
      auto character = [&](int x, int y, int w, int h, char key) {
        button(x, y, w, h, std::string(1, key),
               [input, limit, key] { if (input->size() < limit) *input += key; },
               false, false, true);
      };
      if (mode == 3) {
        for (int digit = 1; digit <= 9; ++digit) {
          int index = digit - 1;
          character(104 + (index % 3) * 94, 222 + (index / 3) * 71, 84, 64, char('0' + digit));
        }
        character(198, 435, 84, 64, '0');
      } else {
        for (int row = 0; row < 4; ++row) {
          const char *keys = keysets[mode][row];
          const int n = std::strlen(keys);
          const int left = (484 - n * 46) / 2;
          for (int col = 0; col < n; ++col)
            character(left + col * 46, 244 + row * 64, 42, 56, keys[col]);
        }
      }
      button(12, 506, 111, 56, mode == 0 ? "ABC" : mode == 1 ? "#+=" : "abc",
             [key_mode] { *key_mode = *key_mode == 3 ? 0 : (*key_mode + 1) % 3; });
      button(127, 506, 74, 56, "123", [key_mode] { *key_mode = 3; }, mode == 3);
      button(205, 506, 148, 56, "Space", [input, limit] { if (input->size() < limit) *input += ' '; },
             false, false, true);
      button(357, 506, 111, 56, "Delete", [input] { if (!input->empty()) input->pop_back(); },
             false, false, true);
      const bool can_toggle=bool(toggle);
      if (toggle) button(12, 624, 222, 68, show_password ? "Hide" : "Show", std::move(toggle));
      button(can_toggle ? 246 : 12, 624, can_toggle ? 222 : 456, 68, submit, std::move(done), true);
    };

    if (sleeping || waking) {
      header("Sticky Music");
      if (deep_notice) {
        d.print(width/2,348,large,black,TextAlign::CENTER,"DEEP SLEEP");
        d.print(width/2,410,primary,black,TextAlign::CENTER,"Press the top button to wake.");
        deep_drawn=esphome::millis();
        return;
      }
      text(16, 338, sleeping ? "Wi-Fi asleep" : "Reconnecting...", true);
      if (sleeping) text(16, 402, "Tap three times or press a side button.");
      if (sleeping && minutes[timeout_index]) text(16,446,std::string("Deep sleep after ")+timeouts[timeout_index]+".");
      return;
    }
    if (touch_check) {
      header("Touch check");
      text(16, 104, "Tap a spot. The cross should follow.");
      text(16, 141, "Hold the physical OK button to exit.");
      if (marker_x >= 0) {
        text(16, 178, std::to_string(marker_x) + ", " + std::to_string(marker_y));
        d.circle(marker_x, marker_y, 13, black);
        d.horizontal_line(marker_x - 20, marker_y, 41, black);
        d.vertical_line(marker_x, marker_y - 20, 41, black);
      }
      return;
    }

    if (setup_visible) {
      auto &s = setup_ui;
      auto back = [this, &s] {
        s.editing = s.entering_ssid = false;
        s.password.clear();
        s.message.clear();
        show_password = false;
      };
      if (s.connecting) {
        header("Joining Wi-Fi");
        text(16, 114, s.ssid, true);
        text(16, 170, "Waiting for a network address");
        return;
      }
      if (s.editing) {
        header(s.entering_ssid ? "Network name" : "Wi-Fi password", back);
        if (!s.entering_ssid) text(16, 104, s.ssid);
        const auto &value = s.entering_ssid ? s.manual_ssid : s.password;
        for(int j=0;j<3;++j) d.rectangle(12+j,144+j,456-2*j,72-2*j,black);
        text(28, 166, s.entering_ssid || show_password ? value : std::string(value.size(), '*'), false, 423);
        keyboard(s.entering_ssid ? s.manual_ssid : s.password, s.entering_ssid ? 32 : 64, s.key_mode,
                 s.entering_ssid ? "Continue" : "Join Wi-Fi",
                 [&s, &wifi] {
                   if (s.entering_ssid) {
                     if (s.manual_ssid.empty()) return;
                     s.ssid = s.manual_ssid;
                     s.entering_ssid = false;
                     s.key_mode = 0;
                   } else s.connect(wifi);
                 }, s.entering_ssid ? std::function<void()>{} : std::function<void()>{[this] {
                   show_password = !show_password;
                 }});
        text(16, 694, s.message);
        return;
      }
      header(s.changing ? "Wi-Fi" : "Connect to Wi-Fi", s.changing ? std::function<void()>{[&s] {
        s.changing = s.scanning = false;
        s.message.clear();
      }} : nullptr);
      if (s.scanning || s.networks.empty())
        text(16, 116, s.scanning ? "Scanning for networks..." : "No networks found. Tap Scan.");
      if (!s.scanning) {
        for (int row = 0; row < 5 && s.offset + row < int(s.networks.size()); ++row) {
          auto network = s.networks[s.offset + row];
          button(0, 72 + row * 100, 480, 100,
                 network.ssid + (network.secured ? "" : "  (open)"),
                 [this, &s, &wifi, network] {
                   s.ssid = network.ssid;
                   s.secured = network.secured;
                   s.password.clear();
                   s.message.clear();
                   s.key_mode = 0;
                   s.entering_ssid = false;
                   s.editing = s.secured;
                   show_password = false;
                   if (!s.secured) s.connect(wifi);
                 }, false, true);
        }
      }
      pair(595, "Previous", s.offset > 0 ? std::function<void()>{[&s] { s.offset -= 5; }} : nullptr,
           "More networks", s.offset + 5 < int(s.networks.size()) ?
             std::function<void()>{[&s] { s.offset += 5; }} : nullptr);
      pair(673, "Hidden network", [this, &s] {
        s.editing = s.entering_ssid = s.secured = true;
        s.manual_ssid.clear();
        s.password.clear();
        s.message.clear();
        s.key_mode = 0;
        show_password = false;
      }, "Scan", [&s, &wifi] { s.scan(wifi); });
      text(16, 752, s.message);
      return;
    }

    if (page==Page::SleepOptions) {
      header(editing_deep?"Deep sleep":"Wi-Fi sleep",[this]{page=Page::Settings;});
      text(20,94,"Time since last interaction");
      for(uint8_t i=0;i<5;++i) {
        int y=144+i*72;
        bool chosen=(editing_deep?timeout_index:idle_index)==i;
        button(0,y,width,72,timeouts[i],[this,i]{set_timeout(i);},chosen,true);
        if(chosen) {
          bool reversed=pressed_button.active && pressed_button.x==0 && pressed_button.y==y;
          for(int j=-2;j<=2;++j) {
            d.line(432,180+i*72+j,440,188+i*72+j,reversed?black:white);
            d.line(440,188+i*72+j,456,170+i*72+j,reversed?black:white);
          }
        }
      }
      stipple(0,538,width,182);
      d.filled_rectangle(20,556,440,146,white);
      d.rectangle(20,556,440,146,black);
      text(32,571,"Both timers start at last use.",false,416);
      text(32,611,"Deep sleep takes priority.",false,416);
      primary_text(32,651,"Press the top button to wake.",416);
      if(connected) nav();
      return;
    }
    if (page == Page::Settings || page == Page::Buttons) {
      if (page == Page::Buttons) {
        header("Side buttons", [this] { page = Page::Settings; });
        primary_text(16,114,"POWER BUTTON");
        button(16,159,224,68,"Wake / Sleep",[this]{mapping.playback=false;save_keys();},!mapping.playback);
        button(240,159,224,68,"Playback control",[this]{mapping.playback=true;save_keys();},mapping.playback);
        text(16,245,"One press plays or pauses.");
        text(16,282,"Two presses skip to the next track.");
        text(16,319,"Three presses return to the previous track.");
        d.filled_rectangle(16,377,448,3,black);
        primary_text(16,408,"UP / DOWN BUTTONS");
        button(16,454,224,68,"Volume + / -",[this]{mapping.tracks=false;save_keys();},!mapping.tracks);
        button(240,454,224,68,"Previous / Next",[this]{mapping.tracks=true;save_keys();},mapping.tracks);
        stipple(0,548,480,112);
        d.filled_rectangle(12,560,456,88,white);
        text(16,565,"Deep sleep: press the top button.");
        text(16,603,"Hold Power for touch diagnostics.");
      } else {
        header("Settings", [this,connected] { go(connected ? (selected>=0?Page::Playing:Page::Speakers) : Page::Connection); });
        button(0,72,480,80,"Wi-Fi", [&wifi] {
          setup_ui.changing = true;
          setup_ui.offset = 0;
          setup_ui.scan(wifi);
        },false,true,false,Detail::Wifi);
        button(0,152,480,80,"Music Assistant", [this] { page=Page::Connection; },false,true,false,Detail::Account);
        button(0,232,480,80,"Side buttons", [this] { page=Page::Buttons; },false,true,false,Detail::Arrow);
        button(0,312,480,80,"Sleep now", [this,&wifi] { sleep(wifi); },false,true,false,Detail::Moon);
        for(int i=0;i<2;++i) {
          int y=392+i*80;
          button(0,y,width,80,i?"Deep sleep":"Wi-Fi sleep",[this,i]{
            editing_deep=i; page=Page::SleepOptions;
          },false,true,false,Detail::Arrow);
          bool inverse=pressed_button.active && pressed_button.x==0 && pressed_button.y==y;
          d.print(416,y+40,small,inverse?white:black,TextAlign::CENTER_RIGHT,timeouts[i?timeout_index:idle_index]);
        }
        stipple(0,568,width,152);
        d.filled_rectangle(16,584,448,120,white);
        d.rectangle(16,584,448,120,black);
        text(28,593,"Both timers start at last use.",false,420);
        text(28,628,"Wi-Fi sleep: triple-tap to wake.",false,420);
        text(28,663,"Deep sleep: press the top button.",false,420);
      }
      if (connected) nav();
      return;
    }
    if (!connected || page == Page::Connection) {
      header("Music Assistant", [this] { page = Page::Settings; });
      if (ma_pair_pin.empty()) {
        text(16, 118, connected ? "Signed in" : "Sign in to Music Assistant", true);
        button(16, 195, 448, 68, connected ? "Change connection" : "Pair with phone",
               [this] { command = Command::Pair; }, true);
        if (connected) button(16, 287, 448, 62, "Forget connection", [this] { command = Command::Disconnect; });
        text(16, 380, ma_pair_status);
      } else {
        text(16, 108, "Scan with your phone to sign in.");
        text(16, 145, ma_pair_address);
        text(16, 183, "Code: " + ma_pair_pin);
        const int modules = pair_qr->get_size();
        const int scale = modules > 0 ? 390 / (modules + 8) : 0;
        if (scale > 0)
          d.qr_code((width - modules * scale) / 2, 444 - modules * scale / 2, pair_qr, black, scale);
        text(16, 675, ma_pair_status);
      }
      return;
    }

    switch (page) {
      case Page::Speakers:
        if(startup_pending && !players_loaded && !players_error) {
          header("Now playing");
          text(16,115,"Connecting to Music Assistant...");
          button(16,186,448,60,"Settings",[this]{ page=Page::Settings; });
          return;
        }
        header("Speakers");
        if (players.empty()) {
          text(16, 115, players_error ? "Music Assistant list unavailable"
                      : players_loaded ? "No speakers available" : "Getting Music Assistant speakers...");
          button(16, 186, 448, 60, "Refresh speakers", [this] { command = Command::Discover; });
        }
        for (int row = 0; row < speaker_count && speaker_offset + row < int(speaker_rows.size()); ++row) {
          const int index = speaker_rows[speaker_offset + row];
          const auto &p = players[index];
          auto entity_id = p.entity;
          const int top=72+row*565/speaker_count;
          const int h=72+(row+1)*565/speaker_count-top;
          bool active = index == selected;
          button(0, top, 480, h, "", [this, entity_id] { select_speaker(entity_id); },
                 active, true);
          bool pressed = pressed_button.active && pressed_button.x==0 && pressed_button.y==top;
          auto color = active != pressed ? white : black;
          const bool grouped = p.state=="playing" && !p.group.empty();
          const auto title = grouped ? p.label + " + " + p.group : p.label;
          const auto subtitle = grouped ? "Playing in group  /  " + p.title : p.detail();
          const bool idle=p.state=="idle" && !active && !pressed;
          if(idle) {
            stipple(3,top+3,474,h-6);
            d.filled_rectangle(13,top+9,360,h-18,white);
          }
          if(active) {
            d.filled_rectangle(398,top+28,66,38,color);
            d.print(431,top+47,primary,color==black?white:black,TextAlign::CENTER,"ON");
          }
          int room=active || idle?350:440;
          d.print(16,top+14,primary,color,TextAlign::TOP_LEFT,fit(title,primary,room).c_str());
          d.print(16,top+52,small,color,TextAlign::TOP_LEFT,fit(subtitle,small,room).c_str());
        }
        tab_rule(72);
        pair(606, "Previous", speaker_offset ? std::function<void()>{[this] { speaker_offset -= speaker_count; command=Command::Discover; }} : nullptr,
             "More speakers", speaker_offset + speaker_count < int(speaker_rows.size()) ?
               std::function<void()>{[this] { speaker_offset += speaker_count; command=Command::Discover; }} : nullptr);
        break;
      case Page::Group: {
        header("Group speakers", [this]{go(Page::Playing);});
        const int root = leader_index(selected);
        if (root<0) { text(16,110,"Select a speaker first."); break; }
        const auto &leader = players[root];
        primary_text(16,98,"Leader: " + leader.label);
        text(16,137,group_pending ? "Updating group..." : players_error ? "Could not refresh speakers" :
             !group_notice.empty() ? group_notice : "Add or remove one speaker at a time.");
        std::vector<int> rows;
        for (bool adding : {false,true}) {
          for (int i=0;i<int(players.size());++i) {
            auto kind=membership(leader,players[i]);
            if (kind!=Membership::Hidden && (kind==Membership::Add)==adding) rows.push_back(i);
          }
        }
        if (group_offset>=int(rows.size())) group_offset=0;
        if (rows.empty()) text(16,210,"No compatible speakers available.");
        for (int i=0;i<6 && group_offset+i<int(rows.size());++i) {
          auto &p=players[rows[group_offset+i]];
          auto kind=membership(leader,p);
          int y=180+68*i;
          primary_text(16,y+19,p.label,296);
          const bool add=kind==Membership::Add;
          if (kind==Membership::Fixed || group_pending || players_error) {
            text(344,y+16,kind==Membership::Fixed ? "Fixed" : add ? "Available" : "In group",false,115);
          } else {
            button(340,y+10,120,48,add ? "+ Add" : "Remove",
              [this,target=leader.entity,id=p.entity,kind,add] {
                int root=leader_index(selected);
                if (group_pending || players_error || root<0 || players[root].entity!=target) return;
                for (auto &current:players) if (current.entity==id && membership(players[root],current)==kind) {
                  group_target=target;
                  group_member=id;
                  group_add=add;
                  group_pending=true;
                  command=Command::Group;
                  break;
                }
              },add);
          }
          d.filled_rectangle(0,y+65,width,3,black);
        }
        d.filled_rectangle(0,602,width,3,black);
        if (group_offset) button(16,620,144,76,"Previous",[this]{group_offset-=6;});
        button(168,620,144,76,"Refresh",[this]{group_notice.clear(); command=Command::Discover;});
        if (group_offset+6<int(rows.size())) button(320,620,144,76,"More",[this]{group_offset+=6;});
        break;
      }
      case Page::Sources: {
        header("Favorites",[this]{go(Page::Library);});
        static constexpr const char *labels[]={"tracks","albums","playlists","radio"};
        button(16,98,448,62,std::string("Favorite ")+labels[int(category)],[this]{
          if(loading) return;
          favorites=true;query.clear();offset=0;browse();
        },false,true,false,Detail::Arrow);
        primary_text(16,174,"INPUTS");
        text(16,207,"Tap a name to play or set the default.");
        auto sources=all_inputs();
        auto preferred=preferred_input();
        if(source_offset>=int(sources.size())) source_offset=0;
        if(sources.empty()) text(16,272,inputs_loading?"Checking Music Assistant...":"No inputs available for this speaker.");
        for(int i=0;i<4 && source_offset+i<int(sources.size());i++) {
          const auto src=sources[source_offset+i];
          int y=244+79*i;
          bool split=!src.owner.empty() && src.owner!=src.name;
          bool active=player().active_source==src.id;
          button(16,y,304,79,split?"":src.name,[this,src] {
            source_id=src.id;
            command=Command::Source;
            message="Switching source...";
          },active,true);
          if (split) {
            bool pressed=pressed_button.active && pressed_button.x==16 && pressed_button.y==y;
            auto ink=active!=pressed?white:black;
            auto name=fit(src.name,primary,276), owner=fit(src.owner,small,276);
            auto [first,h1]=bounds(primary,name);
            auto [second,h2]=bounds(small,owner);
            constexpr int gap=8;
            int top=y+(79-h1-h2-gap)/2;
            d.print(32,top-first,primary,ink,TextAlign::TOP_LEFT,name.c_str());
            d.print(32,top+h1+gap-second,small,ink,TextAlign::TOP_LEFT,owner.c_str());
          }
          bool chosen=preferred==src.id;
          button(320,y,144,79,chosen?"Default":"Set default",[this,src]{save_input(src.id);},chosen);
        }
        text(16,562,message);
        if(source_offset) button(16,620,144,76,"Previous",[this]{source_offset-=4;});
        button(sources.size()>4?168:16,620,sources.size()>4?144:448,76,"Refresh",[this]{if(!inputs_loading) open_inputs(true);});
        if(source_offset+4<int(sources.size())) button(320,620,144,76,"More",[this]{source_offset+=4;});
        break;
      }
      case Page::Mixer: {
        header("Room volume",[this]{go(Page::Playing);});
        const int root=volume_root();
        if(root<0) break;
        const auto &leader=players[root];
        std::vector<int> rows;
        if (!leader.virtual_group) rows.push_back(root);
        for (int i=0;i<int(players.size());++i)
          if (i!=root && !players[i].virtual_group && (leader_index(i)==root ||
              MusicPlayer::contains(leader.members,players[i].entity))) rows.push_back(i);
        if (mixer_offset>=int(rows.size())) mixer_offset=0;
        if(rows.empty()) text(16,126,"No individual speakers available.");
        for(int i=0;i<4 && mixer_offset+i<int(rows.size());++i) {
          const auto &p=players[rows[mixer_offset+i]];
          const int count=std::min(4,int(rows.size())-mixer_offset);
          const int pitch=count<=3?156:113;
          int y=106+i*pitch+(count<=3?18:0);
          primary_text(16,y,caps(p.label),340);
          if(p.volume>=0) d.print(464,y+14,primary,black,TextAlign::CENTER_RIGHT,
              p.muted?"MUTED":(std::to_string(p.volume)+"%").c_str());
          if(i) d.filled_rectangle(22,y-(pitch-92)/2,436,3,black);
          presets(22,y+32,364,p.volume,p.entity);
          button(402,y+34,56,56,p.muted?"@@x":"@@o",[this,id=p.entity,muted=p.muted]{
            volume_request("_mute",!muted,id);
          },p.muted);
        }
        text(16,559,message);
        pair(603,"Previous",mixer_offset ? std::function<void()>{[this]{mixer_offset-=4;}} : nullptr,
             "More rooms",mixer_offset+4<int(rows.size()) ? std::function<void()>{[this]{mixer_offset+=4;}} : nullptr);
        break;
      }
      case Page::History: {
        queue_tabs();
        stipple(0,156,480,96);
        d.filled_rectangle(8,167,464,76,white);
        primary_text(16,178,player().state=="playing" ? "Playing now" : player().last_seen ?
             "Last seen playing "+std::to_string((esphome::millis()-player().last_seen)/60000)+" min ago" :
             "No playback observed since startup");
        text(16,214,message.empty() ? "Latest items from Music Assistant" : message);
        int i=0;
        for(auto &track:player().history) {
          const bool current=i==0 && player().state=="playing" && !player().title.empty() &&
                             track.find(player().title)!=std::string::npos;
          primary_text(16,266+68*i,track,current?350:448);
          if(current) {
            d.filled_rectangle(386,262,78,36,black);
            d.print(425,280,small,white,TextAlign::CENTER,"NOW");
          }
          d.filled_rectangle(0,308+68*i,480,3,black);
          ++i;
        }
        break;
      }
      case Page::Playing: {
        d.filled_rectangle(0,0,width,244,black);
        gauge();
        auto speaker=fit(caps(player().label),small,252);
        int x0,y0,advance,baseline;
        d.get_text_bounds(0,0,speaker.c_str(),small,TextAlign::TOP_LEFT,&x0,&y0,&advance,&baseline);
        const int badge=std::min(276,advance+24);
        d.filled_rectangle(24,20,badge,40,white);
        auto [top,ink_height]=bounds(small,speaker);
        d.print(36,40-top+(small->get_height()-ink_height)/2,small,black,TextAlign::CENTER_LEFT,speaker.c_str());
        const int source_x=36+badge;
        button(source_x,20,40,40,external_input()?"@@M":"@@c",[this]{switch_input();},true);
        d.rectangle(source_x,20,40,40,white);
        d.rectangle(source_x+1,21,38,38,white);
        const std::string title=player().title.empty()?"Nothing playing":player().title;
        const bool mixed=std::any_of(title.begin(),title.end(),[](unsigned char c){return c>=0xE3;});
        auto *face=mixed?primary:hero && fit(title,hero,432)==title?hero:large;
        d.print(24,106,face,white,TextAlign::CENTER_LEFT,fit(title,face,432).c_str());
        d.print(24,153,small,white,TextAlign::CENTER_LEFT,fit(player().artist,small,432).c_str());
        d.filled_rectangle(24,183,432,3,white);
        auto status=caps(player().state + (player().group.empty() ? "" : "  /  Group: "+player().group));
        d.print(24,213,small,white,TextAlign::CENTER_LEFT,fit(status,small,432).c_str());
        const int root=volume_root();
        if (root<0) break;
        auto &main=players[root];
        const int level=grouped(root) && main.group_level>=0 ? main.group_level : main.volume;
        const bool muted=grouped(root)?main.group_muted:main.muted;
        const auto control = [&](const char *action) {
          return [this, action] { control_action = action; command = Command::Control; };
        };

        button(0,244,160,88, "@@b", control("media_previous_track"));
        button(160,244,160,88, player().state == "playing" ? "@@h" : "@@p",
               control("media_play_pause"), true);
        button(320,244,160,88, "@@n", control("media_next_track"));
        tab_rule(244);
        primary_text(22,356,std::string(grouped(root)?"GROUP VOL":"VOL")+
          (level>=0?"   "+std::to_string(level)+"%":"")+(muted?"   MUTED":""),286);
        presets(22,400,436,level,{});
        button(350,344,54,54,muted?"@@x":"@@o",[this,muted]{volume_request("_mute",!muted);},muted);
        button(404,344,54,54,"@@w",[this]{mixer_offset=0;go(Page::Mixer);command=Command::Discover;});
        d.filled_rectangle(22,504,436,3,black);
        text(22,515,external_input()?"CURRENT SOURCE":"UP NEXT",false,310);
        std::string source="External input";
        for(auto &src:all_inputs()) if(src.id==player().active_source) source=src.label();
        primary_text(22,546,external_input()?source:next.empty()?"No upcoming track":next,310);
        button(350,520,54,54,std::string("@@")+char('0'+player().mode),
          [this]{command=Command::Mode;message="Updating mode...";});
        button(404,520,54,54,"@@T",[this]{
          go(Page::PlaybackTimer);command=Command::TimerGet;
        },timer_remaining()!=0);
        button(240,634,218,60,"Group speakers",[this] {
          group_offset=0;
          if (!group_pending) group_notice.clear();
          go(Page::Group);
          command=Command::Discover;
        });
        button(22,634,218,60,"Queue",[this]{if(!queue_loading) queue_page();});
        if(!message.empty()) text(22,589,message);
        else {
          primary_text(22,586,mode_names[player().mode],240);
          if(timer_remaining()) {
            const auto label=timer_label();
            d.get_text_bounds(0,0,label.c_str(),primary,TextAlign::TOP_LEFT,&x0,&y0,&advance,&baseline);
            int cx=458-advance-23;
            for(int r=9;r<=11;++r) d.circle(cx,601,r,black);
            d.filled_rectangle(cx-3,586,7,3,black);
            d.filled_rectangle(cx-1,588,3,4,black);
            d.filled_rectangle(cx-1,595,3,7,black);
            for(int i=-1;i<=1;++i) d.line(cx+i,601,cx+4+i,604,black);
            d.print(458,600,primary,black,TextAlign::CENTER_RIGHT,label.c_str());
          }
        }
        break;
      }
      case Page::PlaybackTimer: {
        header("Sleep timer",[this]{go(Page::Playing);});
        const auto &p=player();
        primary_text(22,88,p.label,302);
        d.print(456,104,small,black,TextAlign::CENTER_RIGHT,grouped(selected)?"GROUP":"SPEAKER");
        text(22,123,p.group.empty()?"Playback timer":p.group);
        int left=timer_remaining();
        for(int i=0;i<6;++i) {
          const int y=171+i*77;
          bool active=left?durations[i] && durations[i]==p.timer_preset:!durations[i];
          button(0,y,width,77,duration_names[i],[this,i,target=p.entity]{
            if(target!=entity()) {message="Speaker changed."; return;}
            timer_choice=durations[i];
            command=Command::TimerSet;
            message="Updating timer...";
          },active,true);
          if(active) {
            auto ink=pressed_button.active && pressed_button.y==y ? black:white;
            for(int j=-2;j<=2;++j) {
              d.line(428,y+38+j,435,y+45+j,ink);
              d.line(435,y+45+j,449,y+30+j,ink);
            }
          }
        }
        primary_text(22,647,message.empty()?(left?timer_label():"No timer set."):message);
        text(22,679,grouped(selected)?"Applies to the whole group.":"Applies to this speaker.");
        break;
      }
      case Page::Queue:
        queue_tabs();
        if (queue_loading || queue_items.empty())
          text(16, 188, queue_loading ? "Loading queue..." : message.empty() ? "Queue is empty" : message);
        for (size_t i = 0; !queue_loading && i < queue_items.size(); ++i) {
          primary_text(20, 156 + 68 * i, std::to_string(queue_offset + i + 1) + ".  " + queue_items[i]);
          d.filled_rectangle(0,201+68*i,480,3,black);
        }
        pair(606, "Previous", queue_offset && !queue_loading ? std::function<void()>{[this] {
          queue_offset -= 6; queue_loading = true; command = Command::QueuePage;
        }} : nullptr, "More tracks", queue_has_more && !queue_loading ? std::function<void()>{[this] {
          queue_offset += 6; queue_loading = true; command = Command::QueuePage;
        }} : nullptr);
        break;
      case Page::Letters: {
        header("Jump to", [this]{page=Page::Library;});
        text(16,104,index_loading ? "Loading index..." : index_message.empty() ?
             "Choose a starting letter or # for other titles." : index_message);
        for (int i=0;i<27;++i) {
          int x=25+(i%5)*88, y=174+(i/5)*88;
          std::string key(1,i==26?'#':char('A'+i));
          bool enabled=!index_loading && letters[i]>=0;
          if (enabled) {
            targets.push_back({x,y,78,78,[this,i]{jump(i);},false,key});
            d.filled_rectangle(x,y,78,78,black);
            d.rectangle(x,y,78,78,white);
          } else {
            stipple(x,y,78,78);
            d.filled_rectangle(x+19,y+17,40,44,white);
          }
          d.print(x+39,y+39,large,enabled?white:black,TextAlign::CENTER,key.c_str());
        }
        break;
      }
      case Page::Library: {
        static constexpr const char *names[]={"Tracks","Albums","Playlists","Radio"};
        static constexpr const char *icons[]={"@@t","@@a","@@v","@@r"};
        header(names[int(category)]);
        for(int i=0;i<4;++i) {
          button(80*i,72,80,56,icons[i],[this,i] {
            if (loading) return;
            category=Category(i);query.clear();favorites=false;
            offset=0;browse();
          },i==int(category));
        }

        button(320,72,160,56,"Favorites",[this]{
          if(!loading) open_inputs(true);
        },favorites);
        tab_rule(72);

        button(0,128,480,59,query.empty() ? std::string("Search ")+(favorites?"favorite ":"")+names[int(category)] : "Search: "+query,[this] {
          if (!loading) {search_draft=query; search_keys=0; page=Page::Keyboard;}
        },!query.empty(),true,false,Detail::Search);
        if (loading || items.empty())
          text(16,253,loading ? "Loading library..." : message.empty() ? "No matches" : message);
        for(size_t i=0;!loading && i<items.size();++i) {
          auto item=items[i];
          button(0,187+64*i,480,64,item.name,[this,item] {
            chosen_name=item.name;
            chosen_uri=item.uri;
            message.clear();
            page=Page::Result;
          },false,true,false,Detail::Chevron);
        }
        d.filled_rectangle(0,638,width,3,black);
        button(16,654,48,48,"@@j",[this] {
          if (loading || index_loading) return;
          index_message.clear();
          for(auto &entry:letters) entry=-1;
          index_loading=true;
          page=Page::Letters;
          command=Command::Letters;
        });
        button(72,654,by_date?136:66,48,by_date?"Date added":"A-Z",[this]{sort_library(false);});
        button(by_date?216:146,654,52,48,descending?"@@d":"@@u",[this]{sort_library(true);});
        if(offset && !loading) button(by_date?276:206,654,48,48,"@@<",[this]{offset=std::max(0,offset-6);browse();});
        if(library_has_more && !loading) button(offset && by_date?336:284,654,offset && by_date?128:180,48,offset && by_date?"More":"More results",[this]{offset+=6;browse();});
        break;
      }
      case Page::Keyboard: {
        header("Search library", [this] { page = Page::Library; });

        for(int j=0;j<3;++j) d.rectangle(12+j,92+j,456-2*j,72-2*j,black);
        auto draft=fit(search_draft,small,366);
        int left,top,advance,baseline;
        d.get_text_bounds(0,0,draft.c_str(),small,TextAlign::TOP_LEFT,&left,&top,&advance,&baseline);
        d.print(28,115,small,black,TextAlign::TOP_LEFT,draft.c_str());
        d.filled_rectangle(31+advance,114,4,28,black);
        d.print(450,128,small,black,TextAlign::CENTER_RIGHT,std::to_string(search_draft.size()).c_str());
        keyboard(search_draft, 64, search_keys, "Search", [this] {
          query = search_draft;

          offset = 0;
          browse();
        });
        break;
      }
      case Page::Result:
        header("Library item", [this] { message.clear(); page = Page::Library; });
        text(16,126,chosen_name,true,448);
        text(16,185,"Play on " + player().label);
        button(16, 498, 448, 86, "Play now", [this] { enqueue = "play"; command = Command::Play; }, true);
        button(16, 600, 448, 86, "Add to queue", [this] { enqueue = "add"; command = Command::Play; });
        text(16,440,message);
        break;
      case Page::Party:
        header("Party");
        if(party_mismatch && party_target==entity()) {
          text(20,112,"Current Party destination");
          primary_text(20,151,party_current,440);
          d.filled_rectangle(0,211,width,3,black);
          text(20,246,"Selected speaker or group");
          primary_text(20,285,party_label(),440);
          text(20,367,"Switching affects all guests.");
          text(20,410,"The setting stays in Music Assistant.",false,440);
          button(16,510,448,76,"Switch Party here",[this,target=party_target]{
            if(party_mismatch && target==entity()) command=Command::SwitchParty;
          },true);
        } else if (invite.empty()) text(16, 128, message.empty() ? "No active invitation" : message,false,448);
        else {
          primary_text(16,106,caps(party_speaker),240);
          d.print(464,120,small,black,TextAlign::CENTER_RIGHT,"Scan to request");
          d.filled_rectangle(16,151,448,3,black);
          const int modules = qr->get_size();
          const int scale = modules > 0 ? 400 / (modules + 8) : 0;
          if (scale > 0) {
            d.rectangle(36,203,408,408,black);
            d.rectangle(37,204,406,406,black);
            d.qr_code((width - modules * scale) / 2, 407 - modules * scale / 2, qr, black, scale);
          }
          else text(16, 224, "Invitation cannot be displayed");
        }
        button(16, 620, 448, 76, "Refresh invitation", [this] { command = Command::Party; });
        break;
      case Page::SleepOptions:
      case Page::Settings:
      case Page::Buttons:
      case Page::Connection:
        break;
    }
    nav();
  }
};

inline MusicUI ui;
