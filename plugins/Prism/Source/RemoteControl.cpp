// Télécommande de Prism Live (voir RemoteControl.h).

#if defined(_WIN32)
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <winsock2.h>
 #include <ws2tcpip.h>
 #include <iphlpapi.h>
#endif

#include "RemoteControl.h"

#include "PluginProcessor.h"

#include <algorithm>

namespace prism::live
{
namespace
{
const char* remotePage = R"HTML(<!doctype html>
<html lang="fr"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no">
<meta name="theme-color" content="#000000">
<title>Prism Live</title>
<style>
:root{--bg:#000;--fg:#fff;--dim:#8c8c99;--tile:#141418;--edge:#3a3a44;--acc:#8f00ff;--red:#ff2d55;--amber:#ffb020;--green:#3ce08a}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent;user-select:none;-webkit-user-select:none}
body{margin:0;background:var(--bg);color:var(--fg);font:600 15px ui-monospace,Menlo,Consolas,monospace;padding:12px 12px 24px}
header{display:flex;justify-content:space-between;align-items:flex-end;margin-bottom:10px}
#look{font-size:34px;letter-spacing:1px}#bpm{font-size:26px;text-align:right}
.dots{display:flex;gap:6px;justify-content:flex-end;margin-top:4px}.dots i{width:12px;height:12px;border-radius:50%;background:#2a2a30}
.dots i.on{background:var(--fg)}.dots i.one{background:var(--red)}
.small{color:var(--dim);font-size:12px}
.set{background:#101014;border-radius:10px;padding:10px;margin-bottom:10px}
#now{font-size:18px;margin-top:2px}#next{color:var(--amber);font-size:14px;margin-top:4px}
.grid{display:grid;gap:8px}.g2{grid-template-columns:1fr 2fr}.g4{grid-template-columns:repeat(4,1fr)}.g3{grid-template-columns:repeat(3,1fr)}
button{background:var(--tile);color:var(--fg);border:1.5px solid var(--edge);border-radius:10px;font:inherit;font-size:20px;padding:0;min-height:64px;touch-action:manipulation}
button.on{background:var(--acc);border-color:#c070ff}button.empty{color:#55555f;border-color:#24242a}
button:active{filter:brightness(1.6)}
#next-b{background:#1f5c3c;border-color:var(--green)}#bo.on{background:var(--red);border-color:#ff7090}
#st.on,#fl1.on,#fl2.on{background:#ddd;color:#000}#aim.on{background:var(--amber);color:#000}#laser.on{background:var(--red);border-color:#ff7090}#drop.on{background:var(--amber);color:#000}#fog.on{background:#9fb6c8;color:#000}
.bank{color:var(--dim);font-size:12px;margin:10px 0 4px}
.msg{display:flex;gap:8px;margin-top:14px}.msg input{flex:1;min-width:0;background:var(--tile);color:var(--fg);border:1.5px solid var(--edge);border-radius:10px;font:inherit;font-size:18px;padding:0 10px;min-height:52px;text-transform:uppercase}
.msg button{min-height:52px;font-size:16px;padding:0 12px}#msgst{color:var(--dim);font-size:12px;margin-top:4px;min-height:16px}
.row{margin-top:8px}#err{color:var(--red);text-align:center;margin-top:10px;min-height:18px}
</style></head><body>
<header><div><div class="small">EN COURS</div><div id="look">-</div></div>
<div><div class="small" id="src"></div><div id="bpm">-</div><div class="dots"><i></i><i></i><i></i><i></i></div></div></header>
<div class="set"><div class="small" id="sett">SETLIST</div><div id="now"></div><div id="next"></div></div>
<div class="grid g2"><button id="prev-b">&lt; PRÉC</button><button id="next-b">SUIVANT &gt;</button></div>
<div class="bank">LOOKS 1-8 (BANQUE A)</div><div class="grid g4" id="looks"></div>
<div class="bank">LOOKS 9-16 (BANQUE B)</div><div class="grid g4" id="looksb"></div>
<div class="grid g4 row"><button id="off">OFF</button><button id="tap">TAP</button><button id="down">TEMPS 1</button><button id="cd">4-3-2-1</button></div>
<div class="grid g4 row"><button id="bo">BLACKOUT</button><button id="st">STROBE</button><button id="fog">FUMÉE</button><button id="drop">DROP</button></div>
<div class="grid g4 row"><button id="aim">BOULE</button><button id="laser">LASER</button><button id="fl1">FLASH G</button><button id="fl2">FLASH D</button></div>
<div class="bank">MESSAGE A L'ÉCRAN (ANNIVERSAIRE, DJ SUIVANT...)</div>
<div class="msg"><input id="msg" maxlength="60" placeholder="TON MESSAGE" autocomplete="off"><button id="msg10">10 S</button><button id="msg30">30 S</button><button id="msgon">FIXE</button><button id="msgoff">X</button></div>
<div id="msgst"></div>
<div id="err"></div>
<script>
const code=new URLSearchParams(location.search).get('code')||'';
const $=id=>document.getElementById(id);
function act(a,n){fetch('/api/action?code='+code+'&do='+a+(n!==undefined?'&n='+n:''),{cache:'no-store'}).then(r=>{if(!r.ok&&!refused(r))$('err').textContent='CODE REFUSE';}).catch(()=>{$('err').textContent='PRISM INJOIGNABLE';});}
const looks=$('looks'),looksb=$('looksb');const lookButtons=[];
for(let i=1;i<=16;i++){const b=document.createElement('button');b.textContent=i;b.onclick=()=>act('look',i);(i<=8?looks:looksb).appendChild(b);lookButtons.push(b);}
$('fog').onclick=()=>act('fog');
function say(sec){const t=$('msg').value.trim();if(!t)return;fetch('/api/message?code='+code+'&s='+sec+'&text='+encodeURIComponent(t),{cache:'no-store'}).then(r=>{$('msgst').textContent=r.ok?'AFFICHE':'CODE REFUSE';}).catch(()=>{$('msgst').textContent='PRISM INJOIGNABLE';});}
$('msg10').onclick=()=>say(10);$('msg30').onclick=()=>say(30);$('msgon').onclick=()=>say(0);
$('msgoff').onclick=()=>{fetch('/api/message?code='+code+'&s=0&text=',{cache:'no-store'});$('msgst').textContent='';};
$('msg').addEventListener('keydown',e=>{if(e.key==='Enter'){e.preventDefault();say(10);$('msg').blur();}});
$('off').onclick=()=>act('look',0);$('tap').onclick=()=>act('tap');$('down').onclick=()=>act('downbeat');
$('bo').onclick=()=>act('blackout');$('drop').onclick=()=>act('drop');
$('prev-b').onclick=()=>act('prev');$('next-b').onclick=()=>act('next');
const st=$('st');let held=null;
const sOn=e=>{e.preventDefault();if(held)return;act('strobe',1);held=setInterval(()=>act('strobe',1),300);st.classList.add('on');};
const sOff=e=>{if(e)e.preventDefault();if(!held)return;clearInterval(held);held=null;act('strobe',0);st.classList.remove('on');};
document.addEventListener('visibilitychange',()=>{if(document.hidden)sOff();});
st.addEventListener('touchstart',sOn);st.addEventListener('touchend',sOff);st.addEventListener('touchcancel',sOff);
st.addEventListener('mousedown',sOn);st.addEventListener('mouseup',sOff);st.addEventListener('mouseleave',e=>sOff(e));
$('aim').onclick=()=>act('aim');$('laser').onclick=()=>act('laser');$('cd').onclick=()=>act('countdown');
function holdBtn(id,a){const b=$(id);let h=null;const on=e=>{e.preventDefault();if(h)return;act(a,1);h=setInterval(()=>act(a,1),300);b.classList.add('on');};
const off=e=>{if(e)e.preventDefault();if(!h)return;clearInterval(h);h=null;act(a,0);b.classList.remove('on');};
document.addEventListener('visibilitychange',()=>{if(document.hidden)off();});
b.addEventListener('touchstart',on);b.addEventListener('touchend',off);b.addEventListener('touchcancel',off);
b.addEventListener('mousedown',on);b.addEventListener('mouseup',off);b.addEventListener('mouseleave',e=>off(e));}
holdBtn('fl1','flash1');holdBtn('fl2','flash2');
function step(s){return s?('LOOK '+s.look+(s.name?'  '+s.name:'')):'';}
function refused(r){if(r.status==403||r.status==429){clearInterval(timer);$('err').textContent=r.status==429?'TROP DE CODES FAUX : ATTENDS 1 MINUTE PUIS RECHARGE':'CODE REFUSE : RESCANNE LE QR CODE SUR L\'ORDINATEUR';return true;}return false;}
function poll(){fetch('/api/state?code='+code,{cache:'no-store'}).then(r=>{if(refused(r))throw 1;if(!r.ok)throw 0;return r.json();}).then(s=>{
$('err').textContent='';$('look').textContent=s.look?('LOOK '+s.look):'LOOK OFF';$('bpm').textContent=s.bpm.toFixed(1);$('src').textContent=s.source;
document.querySelectorAll('.dots i').forEach((d,i)=>{d.className=i==s.beat?(i==0?'one':'on'):'';});
lookButtons.forEach((b,i)=>{b.className=(s.look==i+1?'on ':'')+(s.used[i]?'':'empty');});$('fog').className=s.fog?'on':'';
$('msgst').textContent=s.message?('A L\'ÉCRAN : '+s.message):($('msgst').textContent=='AFFICHE'?'':$('msgst').textContent);
$('aim').className=s.aim?'on':'';$('laser').className=s.laserkill?'on':'';$('laser').textContent=s.laserkill?'LASER COUPÉ':'LASER';
$('off').className=s.look==0?'on':'';$('bo').className=s.blackout?'on':'';$('drop').className=s.drop?'on':'';
const n=s.setlist.length;$('sett').textContent=n?('SETLIST '+(s.pos+1)+' / '+n):('LOOKS MÉMORISÉS'+(s.autolooks?' (LOOKS AUTO)':' (PAS DE SETLIST)'));
$('now').textContent=n?(s.pos>=0?step(s.setlist[s.pos]):'PAS COMMENCÉE'):'PRÉC / SUIVANT : LOOK PRÉCÉDENT / SUIVANT';
$('next').textContent=n?(s.pos+1<n?'ENSUITE : '+step(s.setlist[s.pos+1]):'FIN DE LA SETLIST'):(s.nextlook?'ENSUITE : LOOK '+s.nextlook:'AUCUN LOOK MÉMORISÉ');
}).catch(e=>{if(e!==1)$('err').textContent='PRISM INJOIGNABLE (meme wifi ? appli ouverte ?)';});}
const timer=setInterval(poll,400);poll();
</script></body></html>)HTML";

juce::String jsonEscape (const juce::String& s) { return s.replace ("\\", "\\\\").replace ("\"", "\\\""); }

/** Rang d'une adresse pour la télécommande : 0 = la plus probable pour un téléphone sur le même wifi. */
int addressRank (const juce::IPAddress& a)
{
    const int b0 = a.address[0], b1 = a.address[1];
    if (b0 == 192 && b1 == 168)
        return 0; // box, routeur wifi
    if (b0 == 10)
        return 1;
    if (b0 == 172 && b1 >= 16 && b1 <= 31)
        return 2; // souvent une carte virtuelle (WSL, Hyper-V, Docker)
    if (b0 == 100 && b1 >= 64 && b1 <= 127)
        return 4; // VPN (Tailscale...)
    return 3;
}

#if defined(_WIN32)
/** Windows : adresses des vraies cartes réseau (Wi-Fi, Ethernet) en marche et reliées à une box
    (elles ont une passerelle). Les cartes virtuelles de WSL, Hyper-V, Docker, VirtualBox n'en ont pas,
    et les VPN ne sont ni Ethernet ni Wi-Fi (ou portent leur nom). */
juce::Array<juce::IPAddress> physicalAdapterAddresses()
{
    juce::Array<juce::IPAddress> out;
    ULONG size = 32 * 1024;
    juce::HeapBlock<uint8_t> buffer;
    ULONG result = ERROR_BUFFER_OVERFLOW;
    for (int attempt = 0; attempt < 3 && result == ERROR_BUFFER_OVERFLOW; ++attempt)
    {
        buffer.malloc (size);
        result = GetAdaptersAddresses (AF_INET, GAA_FLAG_INCLUDE_GATEWAYS | GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER,
                                       nullptr, reinterpret_cast<IP_ADAPTER_ADDRESSES*> (buffer.get()), &size);
    }
    if (result != NO_ERROR)
        return out;
    for (auto* ad = reinterpret_cast<IP_ADAPTER_ADDRESSES*> (buffer.get()); ad != nullptr; ad = ad->Next)
    {
        if (ad->OperStatus != IfOperStatusUp || ad->FirstGatewayAddress == nullptr)
            continue;
        if (ad->IfType != IF_TYPE_ETHERNET_CSMACD && ad->IfType != IF_TYPE_IEEE80211)
            continue;
        const auto name = juce::String (ad->Description) + " " + juce::String (ad->FriendlyName);
        bool vpn = false;
        for (auto* word : { "vpn", "tap-", "tailscale", "zerotier", "wireguard", "hamachi" })
            vpn = vpn || name.containsIgnoreCase (word);
        if (vpn)
            continue;
        for (auto* ua = ad->FirstUnicastAddress; ua != nullptr; ua = ua->Next)
            if (ua->Address.lpSockaddr != nullptr && ua->Address.lpSockaddr->sa_family == AF_INET)
            {
                const auto* sin = reinterpret_cast<const sockaddr_in*> (ua->Address.lpSockaddr);
                out.add (juce::IPAddress (reinterpret_cast<const juce::uint8*> (&sin->sin_addr), false));
            }
    }
    return out;
}
#endif

/** Adresses où le téléphone peut joindre ce PC, la plus probable d'abord. */
juce::Array<juce::IPAddress> lanAddresses()
{
    juce::Array<juce::IPAddress> found;
   #if defined(_WIN32)
    found = physicalAdapterAddresses();
   #endif
    if (found.isEmpty()) // (ailleurs, ou si Windows n'a rien trouvé de sûr : toutes les adresses)
        juce::IPAddress::findAllAddresses (found, false);
    juce::Array<juce::IPAddress> out;
    for (const auto& a : found)
        if (a != juce::IPAddress::local() && ! a.toString().startsWith ("169.254") && ! out.contains (a))
            out.add (a);
    std::stable_sort (out.begin(), out.end(), [] (const juce::IPAddress& x, const juce::IPAddress& y) { return addressRank (x) < addressRank (y); });
    return out;
}

juce::String queryValue (const juce::String& query, const juce::String& key)
{
    for (const auto& part : juce::StringArray::fromTokens (query, "&", ""))
        if (part.upToFirstOccurrenceOf ("=", false, false) == key)
            return juce::URL::removeEscapeChars (part.fromFirstOccurrenceOf ("=", false, false));
    return {};
}
} // namespace

RemoteServer::RemoteServer (PrismAudioProcessor& p) : juce::Thread ("Prism remote"), processor (p) {}

RemoteServer::~RemoteServer() { stop(); }

bool RemoteServer::start (int port)
{
    stop();
    listener = std::make_unique<juce::StreamingSocket>();
    if (! listener->createListener (port))
    {
        listener.reset();
        return false;
    }
    listenPort = listener->getBoundPort();
    running.store (true);
    startThread();
    return true;
}

void RemoteServer::stop()
{
    running.store (false);
    if (listener != nullptr)
        listener->close();
    stopThread (2000);
    clients.removeAllJobs (true, 2000);
    listener.reset();
}

juce::StringArray RemoteServer::urls() const
{
    juce::StringArray out;
    for (const auto& a : lanAddresses())
        out.add ("http://" + a.toString() + ":" + juce::String (listenPort) + "/?code=" + juce::String (processor.remoteCode.load()));
    return out;
}

juce::String RemoteServer::handle (const juce::String& pathAndQuery, juce::String& contentType, int& status, const juce::String& client)
{
    requests.fetch_add (1);
    const juce::ScopedLock sl (handleLock);
    const auto path = pathAndQuery.upToFirstOccurrenceOf ("?", false, false);
    const auto query = pathAndQuery.fromFirstOccurrenceOf ("?", false, false);
    status = 200;
    if (path == "/" || path == "/index.html")
    {
        contentType = "text/html; charset=utf-8";
        return juce::String (juce::CharPointer_UTF8 (remotePage)); // page en UTF-8 (accents)
    }
    contentType = "application/json";
    const double now = juce::Time::getMillisecondCounterHiRes() / 1000.0;
    auto& strike = strikes[client];
    if (now < strike.blockedUntil)
    {
        status = 429;
        return "{\"error\":\"bloque\"}";
    }
    if (queryValue (query, "code") != juce::String (processor.remoteCode.load()))
    {
        if (++strike.failures >= 5)
        {
            strike.failures = 0;
            strike.blockedUntil = now + 60.0 * (1 << juce::jmin (strike.lockouts++, 5)); // 1, 2, 4... 32 min
        }
        status = 403;
        return "{\"error\":\"code\"}";
    }
    strike.failures = 0;
    if (strikes.size() > 256) // beaucoup d'adresses (réseau public) : on oublie les anciennes
        for (auto it = strikes.begin(); it != strikes.end();)
            it = (it->second.blockedUntil < now && it->first != client) ? strikes.erase (it) : std::next (it);
    if (path == "/api/action")
    {
        const auto what = queryValue (query, "do");
        const int n = queryValue (query, "n").getIntValue();
        if (what == "look")
        {
            if (n == 0 || processor.hasLook (n))
                processor.selectLook (juce::jlimit (0, PrismAudioProcessor::numLooks, n));
        }
        else if (what == "next")
            processor.setlistStep (1);
        else if (what == "prev")
            processor.setlistStep (-1);
        else if (what == "blackout")
            processor.lightsBlackout.store (! processor.lightsBlackout.load());
        else if (what == "strobe")
            processor.holdStrobeFromRemote (n != 0);
        else if (what == "drop")
            processor.triggerDrop();
        else if (what == "fog")
            processor.fogPuff (5.0); // une bouffée de 5 s par appui
        else if (what == "aim")
            processor.aimLatched.store (! processor.aimLatched.load()); // lyres sur la BOULE / retour au look
        else if (what == "laser")
            processor.lightsLaserKill.store (! processor.lightsLaserKill.load());
        else if (what == "countdown")
            processor.lightsLaserCountdown.fetch_add (1); // laser : 4-3-2-1 sur les 4 temps suivants
        else if (what == "flash1" || what == "flash2")
            processor.flashGroupFromRemote (what == "flash1" ? 1 : 2, n != 0);
        else if (what == "tap")
            processor.tap();
        else if (what == "downbeat")
            processor.liveDownbeat.store (true);
        else
        {
            status = 400;
            return "{\"error\":\"action\"}";
        }
        return "{\"ok\":true}";
    }
    if (path == "/api/message")
    {
        // Message à l'écran : s = secondes (0 = jusqu'à ce qu'on l'enlève) ; texte vide = l'enlever
        const auto text = queryValue (query, "text").replaceCharacters ("\r\n\t", "   ");
        processor.showMessage (text, juce::jlimit (0.0, 600.0, queryValue (query, "s").getDoubleValue()));
        return "{\"ok\":true}";
    }
    if (path == "/api/state")
    {
        juce::String used;
        for (int i = 1; i <= PrismAudioProcessor::numLooks; ++i)
            used << (i > 1 ? "," : "") << (processor.hasLook (i) ? "true" : "false");
        juce::String steps;
        const int length = processor.setlistLength.load();
        const auto names = processor.getSetlistNames();
        for (int i = 0; i < length; ++i)
        {
            steps << (i > 0 ? "," : "") << "{\"look\":" << processor.setlist[(size_t) i].load() << ",\"name\":\""
                  << jsonEscape (i < names.size() ? names[i] : juce::String()) << "\"}";
        }
        const int src = processor.liveSource.load();
        const juce::String source = src == PrismAudioProcessor::sourceLink ? "LINK" : (src == PrismAudioProcessor::sourceAudio ? "AUTO" : "MANUEL");
        const bool drop = processor.dropEnabled.load() && processor.dropState.load() == (int) prism::DropDetector::State::armed;
        juce::String json;
        json << "{\"look\":" << processor.activeLook() << ",\"used\":[" << used << "],\"bpm\":" << juce::String (processor.liveBpm.load(), 2)
             << ",\"beat\":" << (int) std::floor (std::fmod (juce::jmax (0.0, processor.livePpq.load()), 4.0)) << ",\"source\":\"" << source
             << "\",\"blackout\":" << (processor.lightsBlackout.load() ? "true" : "false") << ",\"drop\":" << (drop ? "true" : "false")
             << ",\"pos\":" << processor.setlistPos.load() << ",\"setlist\":[" << steps << "]"
             << ",\"nextlook\":" << processor.nextLook() << ",\"autolooks\":" << (processor.autoLooks.load() ? "true" : "false")
             << ",\"fog\":" << (processor.fogManual() ? "true" : "false")
             << ",\"aim\":" << (processor.aimLatched.load() ? "true" : "false")
             << ",\"laserkill\":" << (processor.lightsLaserKill.load() ? "true" : "false")
             << ",\"message\":\"" << jsonEscape (processor.messageActive() ? processor.getMessage() : juce::String()) << "\"}";
        return json;
    }
    status = 404;
    return "{\"error\":\"404\"}";
}

void RemoteServer::run()
{
    while (! threadShouldExit() && running.load())
    {
        std::shared_ptr<juce::StreamingSocket> client (listener != nullptr ? listener->waitForNextConnection() : nullptr);
        if (client == nullptr)
        {
            if (! running.load())
                break;
            juce::Thread::sleep (20);
            continue;
        }
        // Trop de connexions en attente (réseau public, navigateur trop zélé) : celle-ci est refusée
        if (clients.getNumJobs() > 32)
        {
            client->close();
            continue;
        }
        clients.addJob ([this, client] { serve (*client); });
    }
}

void RemoteServer::serve (juce::StreamingSocket& client)
{
    // Requête : on lit jusqu'à la fin des en-têtes (on n'attend pas de corps), 1 s au plus
    juce::MemoryBlock data;
    char buffer[2048];
    for (int tries = 0; tries < 8 && data.getSize() < 16384 && running.load(); ++tries)
    {
        if (client.waitUntilReady (true, 125) <= 0)
            continue;
        const int got = client.read (buffer, sizeof (buffer), false);
        if (got <= 0)
            break;
        data.append (buffer, (size_t) got);
        if (data.toString().contains ("\r\n\r\n"))
            break;
    }
    if (data.isEmpty())
    {
        client.close(); // connexion ouverte d'avance qui n'a rien demandé
        return;
    }
    const auto request = data.toString();
    const auto firstLine = request.upToFirstOccurrenceOf ("\r\n", false, false);
    const auto parts = juce::StringArray::fromTokens (firstLine, " ", "");
    juce::String body, type = "text/plain";
    int status = 400;
    if (parts.size() >= 2 && (parts[0] == "GET" || parts[0] == "POST"))
        body = handle (parts[1], type, status, client.getHostName());
    const auto bodyUtf8 = body.toStdString();
    juce::String header;
    header << "HTTP/1.1 " << status << (status == 200 ? " OK" : (status == 429 ? " Too Many Requests" : " Error")) << "\r\nContent-Type: " << type
           << "\r\nContent-Length: " << (int) bodyUtf8.size() << "\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n";
    const auto headerUtf8 = header.toStdString();
    client.write (headerUtf8.data(), (int) headerUtf8.size());
    client.write (bodyUtf8.data(), (int) bodyUtf8.size());
    client.close();
}
} // namespace prism::live
