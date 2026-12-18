"""Render deterministic desktop previews and verify touch bounds and edge pixels.
Run from reterminal-sticky after compiling with ESPHome 2026.12.1.
Requires Pillow, qrcode and a C++20 compiler. Fixtures are ASCII only.
Only generated font arrays are read from the build. QR codes are samples.
"""

from pathlib import Path
import re
import subprocess
import json
import qrcode
import tempfile
import itertools
from PIL import Image, ImageFont, ImageDraw

p = Path("tests/check_ui.py")
ns = {"__file__": str(p.resolve())}
exec(p.read_text().split("with tempfile.")[0], ns)
out = Path("previews/v2")
out.mkdir(exist_ok=True)
(out / "screens").mkdir(exist_ok=True)
fonts = {}
bits = {}
sizes = [20, 22, 30, 18, 46]
h = dict(zip(sizes, [26, 29, 39, 23, 60]))
for line in open(".esphome/build/sticky-music/src/main.cpp"):
    if line.startswith("  static constexpr uint8_t uint8_t_id"):
        bits[sizes[len(bits)]] = bytes.fromhex(
            line.split("{")[1].split("}")[0].replace("0x", "").replace(",", " ")
        )
    if line.startswith("  static constexpr font::Glyph font_glyph_id"):
        fonts[sizes[len(fonts)]] = {
            int(c): list(map(int, a))
            for c, *a in re.findall(
                r"\{(\d+), \(\w+ \+ (\d+)\), (\d+), (-?\d+), (-?\d+), (\d+), (\d+)\}",
                line,
            )
        }
stub = ns["stub"].split(" #define EMPTY")[0]
metrics = "".join(
    "case %d:return {%d,%d,%d};" % (s * 1000 + c, a[3], a[5], a[1])
    for s in sizes
    for c, a in fonts[s].items()
    if c < 128
)
stub = (
    stub[: stub.index(" int get_height() const")]
    + """
 int get_height() const {return size==46?60:size==22?29:size==30?39:size==18?23:26;}
 struct Glyph {int offset_y,height,advance;};Glyph g;
 Glyph metric(int c){switch(size*1000+c){"""
    + metrics
    + """default:return {0,0,0};}}
 Glyph*find_glyph(int c){g=metric(c);return &g;}
};
#include <iostream>
#include <cstdio>
using namespace std;
struct Display {
 int get_width(){return 480;} int get_height(){return 800;} int get_size(){return 33;}
 void get_text_bounds(int,int,const char*s,Font*f,esphome::display::TextAlign,int*,int*,int*w,int*){*w=0;while(*s)*w+=f->metric(*s++).advance;}
 void print(int x,int y,Font*f,esphome::Color c,esphome::display::TextAlign a,const char*s){cout<<"P "<<x<<" "<<y<<" "<<f->size<<" "<<int(c)<<" "<<int(a)<<" "<<s<<endl;}
 void printf(int x,int y,Font*f,esphome::Color c,esphome::display::TextAlign a,const char*s,int n){char buf[32];snprintf(buf,sizeof(buf),s,n);print(x,y,f,c,a,buf);}
 void qr_code(int x,int y,Display*,esphome::Color,int scale){cout<<"Q "<<x<<" "<<y<<" "<<scale<<endl;}
"""
    + "".join(
        "template<class...T>void "
        + n
        + '(T...t){cout<<"'
        + n
        + '";((cout<<" "<<int(t)),...);cout<<endl;}\n'
        for n in "fill rectangle filled_rectangle circle filled_circle filled_triangle line horizontal_line vertical_line".split()
    )
    + "};\n"
)
ui = ns["ui"]
code = (
    stub
    + ui[ui.index("enum class Page") :]
    + r"""
int main(int argc, char **){
 Display d; Font small=20,bold=22,large=30,mono=18,hero=46; esphome::wifi::WiFiComponent wifi;
 bool connected=true;
 auto shot=[&](Page p,string name){
 if(argc>1){ui.battery=100;ui.external_power=true;ui.charging=argc>2;}
 ui.page=p;cout<<"@ "<<name<<endl;ui.draw(d,&small,&large,&d,&d,connected,wifi,&mono,&bold,&hero);
 for(auto&t:ui.targets)cout<<"T "<<t.left<<" "<<t.top<<" "<<t.width<<" "<<t.height<<" "<<t.slider<<" "<<t.label<<endl;
 };
 using enum Page;
 ui.battery=78;
 shot(Speakers,"Discovering");ui.players_loaded=true;shot(Speakers,"No speakers");ui.players_error=true;shot(Speakers,"Discovery error");ui.players_error=false;
 MusicPlayer a{"a","Living room","playing","Blue in Green","Miles Davis","Kitchen + Study"};
 a.members={"a","b","c"};a.compatible={"b","c","d","e","f","g","h"};a.group_level=38;a.volume=42;
 MusicPlayer b{"b","Kitchen","playing"},c{"c","Study","playing"};b.parent=c.parent="a";b.volume=35;c.volume=37;
 ui.accept_players({a,b,c,{"d","Bedroom","paused","Daylight"},{"e","Patio","idle"},{"f","Office","idle"},{"g","Dining room","idle"},{"h","Guest room","idle"}});
 shot(Speakers,"Choose speaker");ui.select_speaker("a");shot(Speakers,"Speakers");
 ui.inputs={{"cd","Line-in","CD Player"}};ui.input_player="a";
 ui.next="All Blues / Miles Davis";ui.player().group_level=50;shot(Playing,"Now playing");shot(Group,"Group speakers");shot(Mixer,"Room volume");
 ui.player().active_source="cd";shot(Playing,"Live playback");ui.player().active_source="";
 ui.player().state="paused";ui.player().group_muted=true;shot(Playing,"Paused and muted");ui.player().state="playing";ui.player().group_muted=false;
 shot(Queue,"Empty queue");ui.queue_loading=true;shot(Queue,"Loading queue");ui.queue_loading=false;
 ui.queue_items={"All Blues","Flamenco Sketches","So What","Freddie Freeloader","Autumn Leaves","Milestones"};ui.queue_has_more=true;shot(Queue,"Queue");ui.player().history={"Blue in Green","Take Five","Time After Time","My Funny Valentine","Summertime"};shot(History,"Recent");
 shot(Party,"No invitation");ui.invite="sample";ui.party_speaker="Living room";shot(Party,"Party");
 shot(Library,"No matches");ui.loading=true;shot(Library,"Loading library");ui.loading=false;
 ui.library_has_more=true;
 auto list=[&](int i,string name,vector<string> titles){ui.items.clear();for(auto t:titles)ui.items.push_back({t,"demo"});ui.category=MusicUI::Category(i);shot(Library,name);};
 list(1,"Albums",{"Abbey Road","Aja","Blue Train","Discovery","Kind of Blue","Time Out"});
 list(2,"Playlists",{"Acoustic","Dinner","Focus","Late night","Morning coffee","Weekend"});
 list(3,"Radio",{"City Radio","Classic FM","Jazz FM","Night Radio","Radio One","Studio FM"});
 list(0,"Tracks",{"All Blues","Autumn Leaves","Blue in Green","Daylight","Freddie Freeloader","Milestones"});
 ui.from_library=true;shot(Sources,"Favorites and inputs");ui.inputs.clear();shot(Sources,"No inputs");
 ui.favorites=true;shot(Library,"Favorite tracks");ui.favorites=false;
 ui.by_date=ui.descending=true;ui.offset=6;shot(Library,"Added descending");ui.by_date=ui.descending=false;ui.offset=0;
 for(int i:{3,10,18,24})ui.letters[i]=-1;shot(Letters,"Letter picker");
 ui.search_draft="Blue";shot(Keyboard,"Search");ui.query="Blue";ui.library_has_more=false;list(0,"Search results",{"All Blues","Blue in Green"});
 ui.chosen_name="Blue in Green";shot(Result,"Library item");
 ui.charging=ui.external_power=true;shot(Settings,"Settings");shot(SleepOptions,"Deep sleep options");shot(Buttons,"Side buttons");ui.mapping={true,true};shot(Buttons,"Playback shortcuts");
 shot(Connection,"Signed in");connected=false;shot(Connection,"Sign in");ui.ma_pair_pin="123456";ui.ma_pair_address="http://sticky.example.invalid";shot(Connection,"Phone pairing");
 wifi.online=false;auto&s=setup_ui;s.scanning=true;shot(Settings,"Scanning");s.scanning=false;shot(Settings,"No networks");s.networks={{"Studio Wi-Fi",true},{"Guest",false},{"Workshop",true}};shot(Settings,"Wi-Fi networks");s.changing=true;shot(Settings,"Change Wi-Fi");s.changing=false;
 s.editing=s.entering_ssid=true;s.manual_ssid="Studio";shot(Settings,"Hidden network");s.entering_ssid=false;s.ssid="Studio Wi-Fi";s.password="sample01";
 for(string n:{"Password","Uppercase","Symbols","Numbers"}){shot(Settings,n);s.key_mode++;}
 s.key_mode=0;ui.show_password=true;shot(Settings,"Visible password");s.connecting=true;shot(Settings,"Joining");
 ui.sleeping=true;shot(Settings,"Wi-Fi asleep");ui.deep_notice=true;shot(Settings,"Deep sleep");ui.deep_notice=false;ui.sleeping=false;ui.waking=true;shot(Settings,"Reconnecting");ui.waking=false;ui.touch_check=true;ui.marker_x=210;ui.marker_y=372;shot(Settings,"Touch check");
 connected=true;wifi.online=true;setup_ui={};ui.touch_check=false;ui.charging=ui.external_power=false;ui.message.clear();
 ui.select_speaker("a");ui.player().mode=1;ui.epoch=1800000000U;
 ui.player().timer_preset=30;ui.player().timer_expiry=ui.epoch+1800;
 ui.next="All Blues / Miles Davis";shot(Playing,"Shuffle and timer");shot(PlaybackTimer,"Playback timer");
 for(int i:{2,3,4}){ui.player().mode=i;shot(Playing,MusicUI::mode_names[i]);}
}
"""
)
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / "atlas"
    subprocess.run(
        ["c++", "-std=c++20", "-x", "c++", "-", "-o", exe],
        input=code,
        text=True,
        check=True,
    )
    output = subprocess.check_output([exe], text=True)
    # Test the widest percentage on USB with and without charging.
    for args in (["usb"], ["usb", "charging"]):
        for line in subprocess.check_output([exe, *args], text=True).splitlines():
            if line.startswith("@ "):
                screen = line[2:]
            elif line.startswith("P "):
                _, x, y, size, ink, align, label = line.split(" ", 6)
                if int(y) >= 72:
                    continue
                assert label != "USB", screen
                width = sum(fonts[int(size)][ord(c)][1] for c in label if ord(c) in fonts[int(size)])
                if label == "100%":
                    assert int(align)==3 and int(x)-width >= 372 and int(x)<=424, screen
                else:
                    assert int(x)+width <= 366, (screen,label)

shots = {}
targets = {}
for line in output.splitlines():
    k = line.split(" ")[0]
    if k == "@":
        name = line[2:]
        im = shots[name] = Image.new("1", (480, 800), 1)
        d = ImageDraw.Draw(im)
        targets[name] = []
        continue
    if k == "P":
        x, y, s, c, a = map(int, line.split(" ")[1:6])
        t = line.split(" ", 6)[6]
        f = fonts[s]
        w = sum(f[ord(i)][1] for i in t if ord(i) in f)
        x -= w // 2 if a == 2 else w if a == 3 else 0
        if a:
            y -= h[s] // 2
        for i in t:
            if ord(i) not in f:
                continue
            off, adv, dx, dy, b, r = f[ord(i)]
            for j in range(b * r):
                if bits[s][off + j // 8] & (128 >> (j % 8)):
                    d.point((x + dx + j % b, y + dy + j // b), c)
            x += adv
        continue
    if k == "T":
        a = list(map(int, line.split(" ")[1:6]))
        targets[name].append(
            dict(bounds=a[:4], slider=bool(a[4]), label=line.split(" ", 6)[6])
        )
        continue
    n = list(map(int, line.split()[1:]))
    c = n[-1]
    if k == "fill":
        continue
    x, y, b = n[:3]
    if k == "Q":
        qr = qrcode.QRCode(version=4, border=0)
        qr.add_data("https://example.invalid/" + name.replace(" ", "-"))
        qr.make()
        for j, row in enumerate(qr.get_matrix()):
            for i, v in enumerate(row):
                if v:
                    d.rectangle(
                        (x + i * b, y + j * b, x + i * b + b - 1, y + j * b + b - 1), 0
                    )
    elif "rectangle" in k:
        d.rectangle(
            (x, y, x + b - 1, y + n[3] - 1), c if k.startswith("filled") else None, c
        )
    elif "circle" in k:
        d.ellipse(
            (x - b, y - b, x + b, y + b), c if k.startswith("filled") else None, c
        )
    elif k == "filled_triangle":
        d.polygon(n[:-1], c)
    elif k == "horizontal_line":
        d.line((x, y, x + b - 1, y), c)
    elif k == "vertical_line":
        d.line((x, y, x, y + b - 1), c)
    else:
        d.line(n[:-1], c)
groups = [
    "Choose speaker|Speakers|Now playing|Live playback|Paused and muted|Group speakers|Room volume|Queue|Recent|Party",
    "Tracks|Albums|Playlists|Radio|Favorites and inputs|Favorite tracks|Added descending|Letter picker|Search|Search results|Library item|No inputs|No matches|Loading library|No invitation",
    "Wi-Fi networks|Hidden network|Password|Uppercase|Symbols|Numbers|Visible password|Joining|Sign in|Phone pairing|Signed in|Settings|Change Wi-Fi|Side buttons|Playback shortcuts",
    "Scanning|No networks|Discovering|No speakers|Discovery error|Empty queue|Loading queue|Wi-Fi asleep|Reconnecting|Touch check|Deep sleep|Deep sleep options",
    "Shuffle and timer|Playback timer|Repeat one|Repeat all|Infinite",
]
names = "|".join(groups).split("|")
assert set(names) == set(shots)
manifest = {}
for i, name in enumerate(names, 1):
    fn = f"screens/{i:02}-{name.lower().replace(' ', '-')}.png"
    shots[name].save(out / fn)
    manifest[fn] = targets[name]
(out / "touch.json").write_text(json.dumps(manifest, indent=1))


def font(n):
    return ImageFont.truetype("fonts/IBMPlexSans-Bold.ttf", n)


def sheet(names, path, w, cols):
    a = w // 12
    b = w * 5 // 3
    step = b + 3 * a
    canvas = Image.new(
        "RGB",
        ((w + a) * cols + a, step * ((len(names) + cols - 1) // cols) + a),
        "#dfe6eb",
    )
    dr = ImageDraw.Draw(canvas)
    for i, name in enumerate(names):
        x = a + i % cols * (w + a)
        y = a + i // cols * step
        dr.text(
            (x, y),
            f"{list(manifest)[list(allnames).index(name)][8:10]}   {name}",
            font=font(int(w * 0.072)),
            fill="#16344a",
        )
        canvas.paste(
            shots[name].convert("L").resize((w, b), Image.Resampling.LANCZOS),
            (x, y + int(a * 1.5)),
        )
    canvas.save(path)


allnames = names
sheet(names, out / "All-screens.png", 480, 5)
sheet(
    names[:10] + names[10:15] + [names[i] for i in [17, 18, 20, 36, 38]],
    out / "Overview.png",
    300,
    5,
)

p = out
m = manifest
nav = 0
for f, ts in m.items():
    im = Image.open(p / f)
    for box in [(0,0,480,4),(0,796,480,800),(0,0,4,800),(476,0,480,800)]:
        assert im.crop(box).getbbox() is None, (f,box)
    # Check the actual ink run across the seam, including both cell edges.
    def seam(x, y, dx, dy):
        pixels = [im.getpixel((x+k*dx, y+k*dy)) for k in range(-7, 8)]
        assert pixels.count(0)==3 and pixels[0] and pixels[-1], (f,x,y,pixels)
    if f.startswith("screens/03-"):
        seam(404,350,1,0)
        seam(404,526,1,0)
        seam(240,645,1,0)  # Queue / Group speakers, right cell rendered first
        seam(192,731,1,0)  # navigation
    if f.startswith("screens/54-"):
        seam(240,171,0,1)
    if f.startswith("screens/11-"):
        seam(160,82,1,0)   # album and playlist tabs
        seam(240,251,0,1)  # first two tracks
    if f.startswith("screens/37-"):
        seam(240,152,0,1)
    for t in ts:
        if t["label"].startswith("@@"):
            x,y,w,h=t["bounds"]
            assert im.crop((x+6,y+6,x+w-6,y+h-6)).getextrema()==(0,255),(f,t)
    for a, b in itertools.combinations(ts, 2):
        x, y, w, h = a["bounds"]
        i, j, u, v = b["bounds"]
        assert x + w <= i or i + u <= x or y + h <= j or j + v <= y, (f, a, b)
    for a in ts:
        x, y, w, h = a["bounds"]
        assert 0 <= x < x + w <= 480 and 0 <= y < y + h <= 800, (f, a)
        if w == 480:
            for edge in [0, 479]:
                assert not im.crop((edge, y, edge + 1, y + h)).getbbox(), (f, edge)
    if any(t["label"] == "@@g" for t in ts):
        nav += 1
        for box in [(0, 797, 480, 800), (0, 720, 3, 800), (477, 720, 480, 800)]:
            assert not im.crop(box).getbbox(), (f, box)
    if f.startswith("screens/03-"):
        for i in range(10):
            assert bool(im.getpixel((16 + (2 * i + 1) * 448 // 20, 430))) == (i >= 5)
    if any(t["label"] in ("@@t","Up next","@@b") for t in ts):
        y=244 if any(t["label"]=="@@b" for t in ts) else 72
        assert im.crop((4,y-3,476,y)).getextrema()==(255,255),f
        assert im.crop((0,y,480,y+3)).getbbox() is None,f
print(
    f"{len(m)} screens, {sum(map(len, m.values()))} targets, {nav} navigation edge checks passed"
)
for title, ids in [
    ("V2", [2, 3, 11]),
    ("Controls", [3, 5, 7]),
    ("Details", [13, 17, 37]),
    ("Other", [8, 9, 15, 39, 51]),
]:
    im = Image.new("RGB", (496 * len(ids) - 16, 800), "#d7dce2")
    for i, n in enumerate(ids):
        im.paste(Image.open(p / list(m)[n - 1]), (496 * i, 0))
    im.save(p / (title + ".png"))
