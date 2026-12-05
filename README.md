# levye

Half-Life 2 (Source SDK 2013, HL2MP) modu: levyeyi God of War'daki balta gibi fırlatıp geri çağırmak,
Sekiro gibi kendini saplandığı yere çekmek, saplandığı yerde portal açmak.

## Yapı

- `sdk/`: Valve'ın [source-sdk-2013](https://github.com/ValveSoftware/source-sdk-2013) deposunda değiştirdiğimiz dosyalar, aynı yollarda. Taban commit `SDK_COMMIT`'te.
- `scripts/sync.sh`: `sdk/`'yi choso'daki SDK klonuna (`C:\Users\cobanov\levye\sdk`) kopyalar.
- `scripts/build.cmd`: choso'da repo klonundan çalıştırılır; önce `sdk/`'yi SDK klonuna kopyalar, sonra her seferinde
  VPC ile `game.sln` üretip Release x64 derler (VPC, değişmeyen proje betiklerini atladığı için yeni dosyalar görünmüyordu).
  Oyun açıksa DLL'ler kilitli kalır ve derleme sonunda kopyalama düşer: önce oyunu kapat.

Çalıştırmak için choso'da Steam'den **Source SDK Base 2013 Multiplayer** (ücretsiz, Araçlar) kurulu olmalı.

## Kontroller

Silah olarak yalnız levye ve tabanca var: oyuncu ikisiyle doğar, haritadaki öbür silahlar ve onların
cephanesi kaldırılır (tabanca cephanesi, can ve zırh kalır).

- Sol tık: normal levye vuruşu.
- Sağ tık: levyeyi fırlat. Dönerek uçar, çarptığına hasar verir, kanca ucuyla duvara saplanır; canlıya çarparsa sekip yere düşer.
- Levye dışarıdayken sağ tık ya da R: geri çağır. Yay çizerek döner, yolundakilere vurur, ele oturur.
- Levye saplıyken sol tık: kendini levyeye çek (Sekiro).
  - Yerdeyse ya da alçaktaysa yanına varıp levyeyi alırsın.
  - Duvarda ya da tavandaysa ona asılı kalırsın. Space: levyeyi söküp baktığın yöne sıçra (tırmanmak için).
    Ctrl, sağ tık ya da R: levyeyle birlikte bırak, aşağı düş.
- Levye saplıyken orta tık: saplandığı düz yüzeyde portal aç, levye ele döner. İlki mavi, sonraki turuncu;
  üçüncüsü en eskisinin yerine geçer. Yüzey portala yetmiyorsa (kenar, eğim, cam, kapı, önünde tavan ya da eşya)
  kuru bir tık ve kıvılcım: levye yerinde kalır. Yer bulmak için saplandığı noktanın çevresinde biraz kaydırır.
  - Yürüyerek, zıplayarak ya da düşerek birine girersin, öbüründen çıkarsın; hız ve bakış portalla döner.
  - Portalın içinden öbür tarafı görürsün.
  - Duvardan girip yerdeki portaldan yavaş çıkarsan biraz yukarı fırlayıp baktığın yana adım atarsın,
    yoksa geri düşüp döngüye girerdin.

## Parkur haritası

`changelevel levye_parkur`: bir çukurun üstünde, her biri bir hareketi isteyen istasyonlar. Girince ekrana ne
yapacağın yazılır; çukura düşen, düştüğü istasyonun başına döner.

1. Boşluk: 640 birimlik çukur, karşı platforma at ve çekil.
2. Kule: 768 birimlik duvar. Yükseğe at, çekil, asıl; Space ile sıçra, havadayken üste at ve çekil.
3. Sütunlar: farklı yükseklikte beş dar sütun; senden yüksek olanın yalnız yanı görünür, ona da kuledeki gibi tırman.
4. Portal: çukurdan göğe kadar duvar. Yarığından levye geçer, sen geçemezsin (32 birim, çömelmek 36 ister):
   levyeyi öbür yandaki duvara at, orta tık; sonra bu duvara at, orta tık, içine yürü.
5. Bitiş: turuncu levha başa götürür.

Harita `maps/levye_parkur.py` ile üretilir (yalnız eksenle hizalı kutular). Değiştirdikten sonra choso'da
`scripts\build_map.cmd`: VMF'yi yazar, vbsp/vvis/vrad ile derler, .bsp'yi `sdk/game/mod_hl2mp/maps`'e ve oyuna koyar.
Derleyiciler modun appid arama yollarını reddettiği için kendi `maps/tools/gameinfo.txt`'lerini kullanır;
SDK Base 2013 MP araç malzemeleriyle (nodraw, sky, trigger) gelmediği için onlar `materials/tools`'ta.
Harita oyunda açıkken .bsp değiştirilmez: önce başka haritaya geç.

## Konsol ayarları (sunucu)

`levye_throw_speed`, `levye_throw_gravity`, `levye_throw_damage`, `levye_throw_force`,
`levye_return_damage`, `levye_return_speed`, `levye_return_curve`, `levye_spin`,
model yönü için `levye_roll_offset`, `levye_stick_pitch`, `levye_stick_depth`, `levye_rest_pitch`.
Çekilme (istemciyle paylaşılan): `levye_pull_speed`, `levye_jump_off`.
Silahlar: `levye_pistol_only 0` HL2MP'nin özgün silahlarını geri getirir (sonraki doğuşta ve harita yüklenişinde).
Efektler: `levye_fx 0` iz, parıltı ve ışık patlamalarını kapatır (atış turuncu, dönüş mavi).
Ölçüm: `levye_hitch_ms 25` bu kadar ms'yi aşan kareleri ve atış anlarını konsola yazar.
Portal: `levye_portal_debug 1` portal açılamayınca nedenini (hangi örnek, hangi kontrol) konsola yazar,
`2` her karede giriş kararını da yazar (oyuncu komutlarında çalıştığı için RCON'a değil konsola düşer:
`con_logfile` ile dosyaya al). İstemci: `levye_portal_view 0` içinden görüntüyü kapatır (düz renk),
`levye_portal_light 0` portalların renkli ışığını kapatır.

`sdk/game/mod_hl2mp/cfg/autoexec.cfg` her açılışta `cl_updaterate 66`, `cl_interp_ratio 1` kurar:
varsayılan 20 güncelleme ve 100 ms ara değerlemeyle levye geç beliriyor ve kesik kesik dönüyordu.
Orta tıkı da `+attack3`'e bağlar.

## Test komutları (sv_cheats 1)

RCON'dan da çalışırlar (komutu veren oyuncu yoksa 1 numaralı oyuncuyu kullanırlar):
`levye_test` (fırlat / geri çağır), `levye_pull` (saplı levyeye çekil), `levye_portal` (saplı levyenin yerinde
portal aç), `levye_aim <pitch> <yaw> [x y z]` (çevir, ışınla), `levye_info` (oyuncu, levye, çekilme ve portallar).
RCON'dan `+forward` / `-forward` da yürütür.

choso'da: `scripts/choso/rcon.py` yerel RCON istemcisi (PATH'teki `python` bozuk bir uv yönlendiricisi, tam yolla çalıştır:
`%LOCALAPPDATA%\Programs\Python\Python313\python.exe -I rcon.py ...`); `levye-shot` görevi oyun penceresinin görüntüsünü
`levye\shot.png`'ye alır; `levye-input` görevi `levye\input.txt`'deki adımları (rclick, lclick, mclick, key 0x20,
hold 0x57 800, sleep 500) gerçek girdi olarak oyuna gönderir; `levye-burst` aynı adımlardan sonra seri kare alır (`burst_00.png`..,
sayı ve aralık `levye\burst.txt`'de).
