# levye

Half-Life 2 (Source SDK 2013, HL2MP) modu: levyeyi God of War'daki balta gibi fırlatıp geri çağırmak,
Sekiro gibi kendini saplandığı yere çekmek. Sonraki adım: saplandığı yerde portal açmak.

## Yapı

- `sdk/`: Valve'ın [source-sdk-2013](https://github.com/ValveSoftware/source-sdk-2013) deposunda değiştirdiğimiz dosyalar, aynı yollarda. Taban commit `SDK_COMMIT`'te.
- `scripts/sync.sh`: `sdk/`'yi choso'daki SDK klonuna (`C:\Users\cobanov\levye\sdk`) kopyalar.
- `scripts/build.cmd`: choso'da VPC ile `game.sln` üretip Release x64 derler.

Çalıştırmak için choso'da Steam'den **Source SDK Base 2013 Multiplayer** (ücretsiz, Araçlar) kurulu olmalı.

## Kontroller

- Sol tık: normal levye vuruşu.
- Sağ tık: levyeyi fırlat. Dönerek uçar, çarptığına hasar verir, kanca ucuyla duvara saplanır; canlıya çarparsa sekip yere düşer.
- Levye dışarıdayken sağ tık ya da R: geri çağır. Yay çizerek döner, yolundakilere vurur, ele oturur.
- Levye saplıyken sol tık: kendini levyeye çek (Sekiro).
  - Yerdeyse ya da alçaktaysa yanına varıp levyeyi alırsın.
  - Duvarda ya da tavandaysa ona asılı kalırsın. Space: levyeyi söküp baktığın yöne sıçra (tırmanmak için).
    Ctrl, sağ tık ya da R: levyeyle birlikte bırak, aşağı düş.

## Konsol ayarları (sunucu)

`levye_throw_speed`, `levye_throw_gravity`, `levye_throw_damage`, `levye_throw_force`,
`levye_return_damage`, `levye_return_speed`, `levye_return_curve`, `levye_spin`,
model yönü için `levye_roll_offset`, `levye_stick_pitch`, `levye_stick_depth`, `levye_rest_pitch`.
Çekilme (istemciyle paylaşılan): `levye_pull_speed`, `levye_jump_off`.
Efektler: `levye_fx 0` iz, parıltı ve ışık patlamalarını kapatır (atış turuncu, dönüş mavi).
Ölçüm: `levye_hitch_ms 25` bu kadar ms'yi aşan kareleri ve atış anlarını konsola yazar.

`sdk/game/mod_hl2mp/cfg/autoexec.cfg` her açılışta `cl_updaterate 66`, `cl_interp_ratio 1` kurar:
varsayılan 20 güncelleme ve 100 ms ara değerlemeyle levye geç beliriyor ve kesik kesik dönüyordu.

## Test komutları (sv_cheats 1)

RCON'dan da çalışırlar (komutu veren oyuncu yoksa 1 numaralı oyuncuyu kullanırlar):
`levye_test` (fırlat / geri çağır), `levye_pull` (saplı levyeye çekil), `levye_aim <pitch> <yaw> [x y z]`
(çevir, ışınla), `levye_info` (oyuncu, levye ve çekilme durumu).

choso'da: `scripts/choso/rcon.py` yerel RCON istemcisi; `levye-shot` görevi oyun penceresinin görüntüsünü
`levye\shot.png`'ye alır; `levye-input` görevi `levye\input.txt`'deki adımları (rclick, lclick, key 0x20, sleep 500)
gerçek girdi olarak oyuna gönderir; `levye-burst` aynı adımlardan sonra seri kare alır (`burst_00.png`..,
sayı ve aralık `levye\burst.txt`'de).
