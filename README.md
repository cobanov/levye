# levye

Half-Life 2 (Source SDK 2013, HL2MP) modu: levyeyi God of War'daki balta gibi fırlatıp geri çağırmak.
Sonraki adımlar: saplandığı yerde portal açmak, Sekiro gibi kendini levyeye çekmek.

## Yapı

- `sdk/`: Valve'ın [source-sdk-2013](https://github.com/ValveSoftware/source-sdk-2013) deposunda değiştirdiğimiz dosyalar, aynı yollarda. Taban commit `SDK_COMMIT`'te.
- `scripts/sync.sh`: `sdk/`'yi choso'daki SDK klonuna (`C:\Users\cobanov\levye\sdk`) kopyalar.
- `scripts/build.cmd`: choso'da VPC ile `game.sln` üretip Release x64 derler.

Çalıştırmak için choso'da Steam'den **Source SDK Base 2013 Multiplayer** (ücretsiz, Araçlar) kurulu olmalı.

## Kontroller (adım 1)

- Sol tık: normal levye vuruşu.
- Sağ tık: levyeyi fırlat. Dönerek uçar, çarptığına hasar verir, duvara saplanır; canlıya çarparsa sekip yere düşer.
- Levye eldeyken değil de dışarıdayken sağ tık ya da R: geri çağır. Yay çizerek döner, yolundakilere vurur, ele oturur.

## Konsol ayarları (sunucu)

`levye_throw_speed`, `levye_throw_gravity`, `levye_throw_damage`, `levye_throw_force`,
`levye_return_damage`, `levye_return_speed`, `levye_return_curve`, `levye_spin`,
model yönü için `levye_roll_offset`, `levye_stick_pitch`, `levye_stick_depth`, `levye_rest_pitch`.
