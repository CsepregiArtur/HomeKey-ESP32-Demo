# HomeKey-ESP32-Demo — Document de prezentare a proiectului

> Firmware DIY care aduce **Apple HomeKey** pe hardware ESP32 obișnuit: atingi cu
> iPhone/Apple Watch și se deblochează ușa — fără hardware proprietar.
>
> Acest document descrie **ce este proiectul, cum funcționează, ce a fost forkuit,
> ce s-a adăugat** și **ce a fost pregătit special pentru prezentare**.

---

## Cuprins

1. [Pe scurt (TL;DR)](#1-pe-scurt-tldr)
2. [Ce este și cum funcționează](#2-ce-este-și-cum-funcționează)
3. [Ce a fost forkuit](#3-ce-a-fost-forkuit)
4. [Ce s-a adăugat în fork](#4-ce-s-a-adăugat-în-fork)
5. [Ce s-a pregătit pentru prezentare](#5-ce-s-a-pregătit-pentru-prezentare)
6. [Script scurt de prezentare](#6-script-scurt-de-prezentare)
7. [Documentație și referințe](#7-documentație-și-referințe)

---

## 1. Pe scurt (TL;DR)

- **Proiect:** firmware open-source (MIT) care transformă un ESP32 + cititor NFC într-un
  cititor **Apple HomeKey** și un accesoriu de tip lacăt în Apple Home.
- **Fork din:** [`rednblkx/HomeKey-ESP32`](https://github.com/rednblkx/HomeKey-ESP32) (upstream, MIT).
- **Fork-ul acesta adaugă:** arhitectură multi-nod („Household"), backup-uri criptate și semnate,
  control MQTT autentificat, componentă Home Assistant, carduri guest NFC, OTA pe două sloturi,
  suport ESP32-C3 și hardening de securitate (implementat, oprit implicit).
- **Pentru prezentare:** un demo fizic cu **două plăci** — ESP32-C3 + PN532 („lacătul") și
  **Wemos D1 mini + releu** („yala ușii") — care comunică direct prin Wi-Fi, fără router,
  cloud sau broker. La fiecare card acceptat, releul clică.

---

## 2. Ce este și cum funcționează

**Ce este.** În loc să cumperi un lacăt inteligent certificat HomeKey, legi un cititor NFC (PN532)
la un ESP32, flash-uiești acest firmware, iar dispozitivul devine un cititor HomeKey plus un
accesoriu de tip lacăt în Apple Home. Atingi cu iPhone/Apple Watch și se deblochează.

**Cum funcționează (fluxul):**

```
iPhone / Apple Watch ──NFC──► PN532 ──SPI──► ESP32
                                              │
              ┌───────────────────────────────┼───────────────────────────┐
              ▼                ▼               ▼                          ▼
        DigitalDoorKey     LockManager      HomeSpan (HomeKit)      MQTT / Web UI
        (HomeKey crypto)   (starea lacătului)  (Apple Home)          (Home Assistant, browser)
                                              │
                                              ▼
                                     GPIO / releu / NeoPixel (acțiune fizică)
```

- **Nucleul criptografic** (`components/DigitalDoorKey`): protocolul HomeKey inversat de
  comunitate — ECP/NDEF, flow Fast/Slow, schimb de chei, canal securizat. Acceptă și **Aliro**
  (standardul succesor), selectabil la compilare.
- **`LockManager`** este **singura sursă de adevăr** pentru starea lacătului
  (`LOCKED / UNLOCKED / UNLOCKING / LOCKING / JAMMED / UNKNOWN`).
- **Design bazat pe evenimente** (`app_event_loop`): manager-ele (NFC, HomeKit, MQTT, Web,
  Hardware) comunică prin evenimente, nu prin apeluri directe.
- **Funcționează local**: deblocarea prin HomeKey nu depinde de Home Assistant, MQTT sau
  internet. Integrarea smart-home este opțională.
- **Interfață Web** (Svelte 5 + Tailwind) pentru configurare, loguri live și diagnostic.

**Module principale (`main/`):**

| Modul | Rol |
|---|---|
| `NfcManager` | Orchestrarea NFC: task de polling, prezența tag-ului, autentificare HomeKey |
| `LockManager` | Mașina de stări a lacătului; singura sursă de adevăr |
| `HomeKitLock` | Accesoriul HomeKit (HomeSpan): LockMechanism, NFCAccess, baterie |
| `MqttManager` | Bridge smart-home: stare, evenimente, comenzi, HA discovery |
| `WebServerManager` | HTTP/HTTPS + WebSocket, REST API, streaming loguri |
| `HardwareManager` | Ieșiri GPIO/releu, NeoPixel, feedback vizual, buton alternativ |
| `ConfigManager` / `ReaderDataManager` | Persistență în NVS (configurare + credențiale HomeKey) |

---

## 3. Ce a fost forkuit

- **Upstream (original):** [`rednblkx/HomeKey-ESP32`](https://github.com/rednblkx/HomeKey-ESP32),
  licență MIT. De aici vin **toată funcționalitatea HomeKey / NFC / HomeKit** de bază:
  protocolul, modelul de accesoriu HomeKit, logica lacătului, topicurile MQTT existente.

  **Ce face upstream (funcționalități de bază):**

  1. **Deblocare cu tap HomeKey** — iPhone / Apple Watch, cu *Express Mode* (fără a debloca
     telefonul), *Power Reserve* (funcționează și cu bateria descărcată) și autentificare sub 300 ms.
  2. **Cititoare NFC multiple** în spatele interfeței `INfcReader`: PN532 (SPI), PN7160 (SPI) și
     ST25R3916 (I2C) — ultimele două în release dev.
  3. **HomeKit nativ** (HomeSpan): accesoriu *LockMechanism* + *NFCAccess*, pairing cu cod,
     stări de lacăt extinse (jammed, unlocking etc.).
  4. **MQTT + Home Assistant Discovery**: publicare stare, evenimente, recepție comenzi și
     detectare automată a dispozitivului.
  5. **Web UI modern** (Svelte 5 + Tailwind, actualizări live prin WebSocket): configurare
     fără recompilare și **actualizare firmware OTA** din browser.
  6. **Mașină de stări a lacătului** (`LockManager`) + control GPIO pentru releu/încuietoare,
     LED/NeoPixel și buton fizic (`HardwareManager`).
  7. **Persistență în NVS** (`ConfigManager`, `ReaderDataManager`): configurare, chei și
     credențiale HomeKey.
  8. **Suport Ethernet** (W5500, DM9051, KSZ8851, LAN8720/8710, TLK110, RTL8201, DP83848,
     KSZ8041, KSZ8081), pe lângă Wi-Fi.
  9. **Arhitectură modulară, pe evenimente** (pub/sub) + logging detaliat cu sink WebSocket.
  10. **Firmware gata compilat** (release `*.firmware.factory.bin`) și variante cu
      *flash encryption* activat; totul MIT, fără hardware proprietar.

- **Acest fork:** `CsepregiArtur/HomeKey-ESP32` (checkout local `HomeKey-ESP32-Demo`).
- **Ce rămâne neatins față de upstream:**
  - protocolul HomeKey/NFC (`DigitalDoorKey`),
  - logica `LockManager`,
  - modelul HomeSpan/HomeKit,
  - topicurile și payload-urile MQTT existente.

Modificările din acest fork sunt **aditive** peste aceste componente.

> Comparația completă fork vs. upstream: [docs/content/fork-vs-upstream.md](docs/content/fork-vs-upstream.md).

---

## 4. Ce s-a adăugat în fork

### 4.1 Arhitectură multi-nod („Household")

Cea mai mare diferență față de upstream — care tratează fiecare dispozitiv independent.

- Un **household** grupează mai multe noduri (poartă, casă, garaj, atelier) care împart
  încredere și material de recuperare.
- Fiecare nod are **identitate Ed25519 proprie**, niciodată clonată.
- Noduri pot fi **înscrise** (provision), **înlocuite** (recovery) și **raportate** (household,
  node, health).
- Module noi: `HouseholdManager`, `NodeIdentityManager`, `ProvisioningManager`, `BackupManager`,
  `RestoreManager`, `SecurityManager`, `AuditManager`, `HealthManager`.
- **Provisioning** prin coduri de asociere de unică folosință, cu expirare și protecție la replay.

### 4.2 Backup și restore

- Backup **criptat** (XChaCha20-Poly1305) + **semnat** (Ed25519), versionat, cu cheie derivată
  prin BLAKE2b din secretul de recuperare (`BLAKE2b("HK-HOUSEHOLD-BACKUP-v1", secret || salt)`).
- Cheile private ale cititorului și cheile persistent ale endpoint-urilor sunt **excluse prin
  design** (nu se clonează identitatea). Opțional, `include_credentials` le include.
- Formate viitoare/necunoscute sunt **respinse** (fail closed).

### 4.3 MQTT + Home Assistant

- Namespace household suplimentar, **backward-compatible** cu topicurile legacy:

  ```
  homekey/household/<household_id>/nodes/<node_id>/
  ├── state · status · health · security
  ├── backup/{status,last}
  ├── last_auth
  └── command/{lock,unlock}      # autentificat HMAC-SHA256
  ```

- Comenzi lock/unlock **autentificate HMAC-SHA256**, cu fereastră de timp ±300 s și protecție
  anti-replay (nonce); `unlock=true` simplu **nu** este acceptat niciodată.
- **HA Discovery** extins: online/health/backup/security/firmware/last_auth.
- Componentă Home Assistant separată **`homekey_household`**: transport **HTTPS cu certificat
  fixat, fără broker**, pe lângă MQTT.

### 4.4 Carduri guest NFC

- Carduri NTAG213/215/216 învățate și acceptate **local**, ca o credențială separată de HomeKey.
- Payload criptat (XChaCha20-Poly1305) legat de UID-ul cardului; valabilitate opțională,
  revocare individuală.
- Într-o gospodărie cu mai multe noduri, tabelul de carduri se distribuie prin MQTT, astfel încât
  fiecare nod să verifice independent, offline.
- Maxim 16 carduri/nod; necesită PN532. **Nu** sunt credențiale HomeKey (memoria NTAG e clonabilă).

### 4.5 Actualizări firmware (OTA) și platforme

- **OTA pe două sloturi** (`ota_0`/`ota_1` + `otadata`) prin LAN, cu HTTPS + autentificare și
  **rollback** dacă noul firmware nu confirmă pornirea; alternativ flash serial.
- `scripts/ota_update.py`: detectează dispozitivul, alege calea potrivită, poate actualiza mai
  multe dispozitive într-o sesiune, certificat fixat prin amprentă.
- Suport **ESP32 clasic și ESP32-C3**, auto-detectat la flash (offset bootloader și pini NFC
  diferiți per cip).

### 4.6 Securitate (implementată, oprită implicit)

- **Flash encryption**, **Secure Boot V1** și **NVS encryption** sunt implementate, dar
  **dezactivate implicit** — placa rămâne complet reversibilă (niciun eFuse ars).
- Activarea este un rollout **ireversibil** documentat (Path 1 → Path 2).
- Jurnal de **audit** limitat (256 evenimente), snapshot de **health**, stare de **securitate**
  (fără scor numeric).

**Unde stau secretele.** Datele HomeKey (identitatea cititorului + cheile publice ale
dispozitivelor înrolate) stau în NVS, în blobul `READERDATA` (namespace `SAVED_DATA`);
cheile de pairing HomeKit în namespace-ul `HAP`. Fără flash encryption ele sunt
**lizibile pe serial** — un `esptool read_flash` le scoate în clar; cu Path 2 devin
**ciphertext AES** cu cheia în eFuse BLK1, deci un dump de flash nu mai dezvăluie cheile.

| Protecție | Setare | Efect |
|---|---|---|
| Flash encryption | `CONFIG_SECURE_FLASH_ENC_ENABLED` | Tot flash-ul (app, NVS, LittleFS) e AES-criptat cu o cheie per-dispozitiv în eFuse BLK1, necitibilă din software |
| Encrypted NVS | `CONFIG_NVS_ENCRYPTION` + `CONFIG_SECURE_FLASH_ENC_USE_ENCRYPTED_NVS` | Cheile NVS stau în partiția dedicată `nvs_keys`; Wi-Fi, materialul HomeKey și toată configurația sunt ciphertext |
| Secure Boot V1 | `CONFIG_SECURE_BOOT` + `CONFIG_SECURE_BOOT_V1_ENABLED` | Bootloader-ul și aplicația trebuie semnate cu cheia din eFuse BLK2; doar firmware semnat bootează (ECDSA‑P256 — V2/RSA nu există pe ESP32 clasic) |

**Compromisuri, ca imaginea să fie completă:**

- Activarea este **ireversibilă** și **distruge datele existente** la primul boot (flash-ul se
  criptează *in place*): Wi-Fi, pairing-ul HomeKit și enrolment-ul HomeKey se pierd, urmează
  re-provisionare completă. Layout-ul de partiții se schimbă (`nvs_keys`, tabelă la `0xD000`),
  deci **OTA de pe un build vechi nu mai e posibil** — e obligatoriu un flash serial.
- Criptarea + Secure Boot apără **confidențialitatea la repaus** și **integritatea
  firmware-ului**; nu fac dispozitivul „tamper-proof". Accesul fizic rămâne un risc de
  **denial of service** (distrugere, glitch, reboot-uri repetate), iar fault-injection nu este
  revendicat ca blocat.
- Restul suprafeței se închide separat: autentificare Web UI + HTTPS, MQTT cu TLS și
  utilizator/ACL per dispozitiv, fără port-forwarding către internet.

> Detalii și procedura pas cu pas: [docs/content/security.md](docs/content/security.md),
> [docs/content/PATH2_SECURITY_ROLLOUT.md](docs/content/PATH2_SECURITY_ROLLOUT.md).

### 4.7 Eliminat față de upstream

Pentru a elibera flash pentru al doilea slot OTA:

- **Ethernet** (Wi-Fi only).
- Cititoarele **PN7160/PN7161** și **ST25R3916** — rămâne **doar PN532 (SPI)**.

### 4.8 Web UI — pagini noi

`household`, `node`, `health`, `security`, `audit`, `backup`, `recovery`, `provision`, `update`,
`guest tags` (pe lângă paginile existente: Misc, MQTT, Actions, Logs).

---

## 5. Ce s-a pregătit pentru prezentare

Commit-ul `side test: Project Demo` conține un **demo fizic cu două plăci**, gândit pentru
prezentare live. Detalii complete: [d1_relay/README.md](d1_relay/README.md).

### 5.1 Scenariul demo

```
ESP32-C3 + PN532        =  „lacătul" (citește și verifică cardul)
Wemos D1 mini + releu   =  „yala ușii" (declanșează releul)
```

Cele două plăci comunică **direct, prin Wi-Fi propriu, fără router, cloud sau broker MQTT**.

### 5.2 Componente adăugate pentru demo

| Componentă | Rol |
|---|---|
| [main/PropRelayNotifier.cpp](main/PropRelayNotifier.cpp) | La **fiecare tap acceptat** (HomeKey sau guest), trimite un `GET http://192.168.4.1/unlock` către D1, pe un task FreeRTOS separat (nu blochează event loop-ul). Declanșează pe *tap*, nu pe starea lacătului — deci clic la fiecare atingere. |
| [d1_relay/d1_relay.ino](d1_relay/d1_relay.ino) | Firmware-ul D1: creează AP „HomeKey-Demo" (192.168.4.1), server HTTP (`/unlock`, `/status`, `/off`, pagină de test manuală), pulsează releul 2 s, token opțional. |
| [main/include/defaults.h](main/include/defaults.h) | Setări `PROP_RELAY_*` + **override Wi-Fi de demo**: dispozitivul HomeKey se alătură automat AP-ului D1 la fiecare boot, fără configurare manuală. |
| [scripts/build_esp32c3.sh](scripts/build_esp32c3.sh) | Build + flash pentru ESP32-C3, cu workaround pentru problema de assembler RISC-V pe macOS. |
| [main/HardwareManager.cpp](main/HardwareManager.cpp) + [data/src/lib/components/AppActions.svelte](data/src/lib/components/AppActions.svelte) | **Animație NeoPixel de standby** (Breathing / Center Wave / Chase / Rainbow) + număr de LED-uri, configurabil din Web UI — efect vizual pentru prezentare. |

### 5.3 Cum se rulează demo-ul

1. Pornește **D1 mini** — ridică AP-ul `HomeKey-Demo`.
2. Pornește **dispozitivul HomeKey** — se alătură automat AP-ului (override Wi-Fi) în ~10 s.
3. Atinge un card înrolat.
4. Releul clică 2 s. Atinge din nou — clică din nou, de fiecare dată.
5. În log-ul serial HomeKey apare: `[PropRelay] Relay triggered (source=2, HTTP 200)`.

**Test manual al releului** (fără card): din MacBook, alătură-te rețelei `HomeKey-Demo` și deschide
`http://192.168.4.1/`, sau:

```bash
curl http://192.168.4.1/status
curl http://192.168.4.1/unlock     # pulsează releul
curl http://192.168.4.1/off        # forțează oprirea
```

### 5.4 Ce se arată live

- Log-ul **D1**: `[relay] ON for 2000 ms (trigger #N)`.
- Log-ul **HomeKey**: `[PropRelay] Relay triggered (source=2, HTTP 200)`.
- Pagina manuală a D1 la `http://192.168.4.1/` — fallback dacă un card nu se comportă cum trebuie.

# Terminal 1
arduino-cli monitor -p /dev/cu.usbserial-1420 -c baudrate=115200 \
  | tee -a ~/d1.log

# Terminal 2
./scripts/build_esp32c3.sh monitor /dev/cu.usbmodem1101 \
  | tee -a ~/homekey.log

# O singură comandă care deschide ambele

osascript <<'EOF'
tell application "Terminal"
  do script "cd ~/HomeKey-ESP32-Demo && arduino-cli monitor -p /dev/cu.usbserial-1420 -c baudrate=115200"
  do script "cd ~/HomeKey-ESP32-Demo && ./scripts/build_esp32c3.sh monitor /dev/cu.usbmodem1101"
  activate
end tell
EOF

> **Notă:** override-ul Wi-Fi de demo este o setare de **build-time pentru prezentare**, nu o
> funcție de produs. Se revine la utilizarea normală setând `PROP_RELAY_ENABLED 0` și
> `PROP_RELAY_WIFI_SSID ""`, apoi reflash-ând HomeKey-ul.

### 5.5 Limite ale demo-ului

- Override-ul Wi-Fi suprascrie configurația din Web UI la fiecare boot (intenționat, pentru demo).
- AP-ul D1 este izolat și doar pe 2,4 GHz — pentru demo se folosește calea locală a cardului.
- Releul este un driver de sarcină pentru demo, nu un controller certificat de yală.

---

## 6. Script scurt de prezentare

**Varianta de 30 de secunde:**

> „Dispozitivul HomeKey este lacătul — citește cardul NFC și îl verifică. D1 mini e un stand-in
> pentru yala ușii: găzduiește propria rețea Wi-Fi izolată și un releu. La fiecare card acceptat,
> HomeKey trimite o singură cerere HTTP pe acea rețea, iar releul clică. Fără cloud, fără router,
> fără broker — cele două plăci vorbesc direct."

**Structură sugerată pe slide-uri:**

1. **Problema** — lacăte HomeKey certificate sunt scumpe și proprietare.
2. **Soluția** — un ESP32 + PN532 devine cititor HomeKey (tap cu iPhone/Watch).
3. **Cum funcționează** — diagrama NFC → ESP32 → (HomeKit / MQTT / GPIO).
4. **Fork vs. upstream** — ce vine de la original, ce aduce acest fork.
5. **Adăugiri** — household, backup criptat/semnat, MQTT autentificat, guest tags, OTA, securitate.
6. **Securitate** — flash encryption + NVS encryption + Secure Boot V1 sunt **implementate dar
   oprite implicit**; activarea (Path 2) e **ireversibilă** (ars eFuse), cere **re-provisionare**
   completă și flash serial. Azi secretele stau în NVS în clar; ele apără la repaus, nu fac
   dispozitivul „tamper-proof".
7. **Demo live** — două plăci, card → releu, fără cloud/router/broker.
8. **Concluzie** — securitate + simplitate + extensibilitate, pe hardware ieftin.

---

## 7. Documentație și referințe

| Resursă | Conținut |
|---|---|
| [README.md](README.md) | Prezentarea generală și lista de diferențe față de upstream |
| [PROJECT_OVERVIEW.md](PROJECT_OVERVIEW.md) | Descriere tehnică detaliată a arhitecturii |
| [docs/content/fork-vs-upstream.md](docs/content/fork-vs-upstream.md) | Comparație completă fork vs. upstream |
| [docs/content/household.md](docs/content/household.md) | Arhitectura multi-nod, identitate, backup |
| [docs/content/security.md](docs/content/security.md) | Model de securitate și threat model |
| [docs/content/updates.md](docs/content/updates.md) | OTA pe două sloturi și migrare |
| [docs/content/guest-tags.md](docs/content/guest-tags.md) | Carduri guest NFC și limitele lor |
| [d1_relay/README.md](d1_relay/README.md) | Demo-ul de prezentare (D1 mini + releu) |
| [CAPABILITATI_HOMEKEY.md](CAPABILITATI_HOMEKEY.md) | Lista de capabilități și statusul lor |
| [plan.md](plan.md) | Planul de hardening și validare (faze, teste) |

**Documentație online:** <https://csepregiartur.github.io/HomeKey-ESP32/>
**Upstream / original:** <https://github.com/rednblkx/HomeKey-ESP32>
