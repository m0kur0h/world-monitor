# WORLD MONITOR

[日本語](README.md) | **English**

A Windows app that brings the world's public data together on a 3D globe: aircraft, satellites, ships, public traffic cameras, weather, disasters, politics, TV, music, crypto prices and more. It is written in C++20 and uses no third-party libraries (Direct3D 11 / Direct2D / WinHTTP / Media Foundation).

![Overview screen with the 3D globe and key world figures](docs/images/en/overview.jpg)

## Screenshots

**3D terrain (Mount Fuji)**

![3D terrain with Mount Fuji seen at an angle](docs/images/en/terrain.jpg)

**Nine public cameras at once**

![Video from nine public traffic cameras side by side](docs/images/en/cameras.jpg)

**Following an aircraft**

![3D view from behind an airliner in flight, with route details](docs/images/en/aircraft.jpg)

**AI model rankings**

![List of AI models ordered by overall capability](docs/images/en/ai-models.jpg)

Captured on 2026-12-31. High-frequency aircraft reception was switched off for the aircraft picture. Map imagery providers are credited inside each picture.

## Getting started

There is no prebuilt executable in this repository, so build it yourself.

**You need**

- Windows 10 or 11 (tested on Windows 11 and Windows 10 22H2) and a GPU that supports Direct3D 11
- Visual Studio 2022 with the "Desktop development with C++" workload
- An internet connection

**Steps**

1. On GitHub, choose Code → Download ZIP and extract it, or run `git clone https://github.com/m0kur0h/world-monitor.git`.
2. Double-click `build.bat`, or run it in a terminal:

   ```powershell
   .\build.bat
   ```

3. Run `build\WorldMonitor.exe`. The first start takes a little longer because it downloads the globe imagery.

To run the unit tests as part of the build:

```powershell
.\build.bat test
```

You can change the display language on the Settings screen (設定). Translations in the `lang` folder are embedded in the executable at build time. Downloaded data and your settings are stored in the `data` folder next to the executable.

## Controls

| Input | Action |
|---|---|
| Left drag / wheel | Rotate the globe / zoom towards the mouse pointer (down to about 250 m, or about 1.7 km where only 10 m imagery exists) |
| + / − / 3D / North buttons, bottom right | Zoom in or out, tilt for a 3D view, turn north up |
| Right drag | Tilt and turn the view (terrain looks three-dimensional when zoomed in). In the aircraft view, orbit the aircraft |
| Click | Select an aircraft, satellite, ship, airport, camera, earthquake, disaster or country |
| Buttons at the bottom | Show or hide trails, airports, ships, disasters, rain, submarine cables and other layers |
| Ctrl+K | Search everything: countries, flights, satellites, airports, ships, cameras, TV channels, coins, AI models and screens. Coordinates such as `35.68, 139.76` also work |
| ☆ (top right of the details panel) | Add to favorites |
| Time machine | Replay up to one hour of the aircraft movement received since start, at 10x to 300x speed |
| "Enlarge" / "Full screen" on TV | Show the video large in the centre / across the whole screen. Wheel zooms up to 12x, drag moves, double-click toggles full screen, Esc goes back. "Back" and "Next" switch between channels of the same country |
| F11 | Full screen |

## Screens and data sources

| Screen | Contents | Sources | Updates |
|---|---|---|---|
| Overview | Key figures, earthquakes, world news | USGS, NHK, BBC, Google News | 3–5 min |
| AI models | Overall ranking, rankings by field (chat, web development, image, video, search, documents), prices, context size | Epoch AI (CC BY), LMArena, OpenRouter | 3–6 h |
| Politics | Heads of state and government, form of government, political news by country | Wikidata, Google News | 1 day / 15 min |
| TV | Channels by country, live viewing, enlarged and full-screen view, today's programmes | iptv-org, TVmaze | 1 day / 1 h |
| Music | Search across songs, artists and radio, charts by country, continuous playback | iTunes Search, Apple Music RSS, Audius, Internet Archive, Radio Browser | On search / 1 h |
| Population | World population counter, country ranking | World Bank | Estimated from statistics |
| Weather | Temperature in each capital, air quality (AQI, PM2.5), UV, 48-hour and 7-day forecasts | Open-Meteo | 30 min–1 h |
| Crypto | Prices and candlesticks for 24 coins, market sentiment index | Binance, alternative.me | About 1 s (WebSocket) |
| Aircraft | Positions, search, tracking, 3D aircraft view, route and time left, photos, filters for military, emergency and helicopters | adsb.fi, adsb.lol, OpenSky, adsbdb, airport-data.com, OurAirports | See below |
| Satellites | Positions and orbits of all active satellites, tracking, pass predictions for the selected country's capital | CelesTrak (computed with SGP4) | Every second |
| Ships | Position, type and destination of ships around the Baltic Sea | Digitraffic (AIS) | 10 s |
| Cameras | Live video from public traffic cameras, nine at once, enlarged view | See below | Video is live; stills are checked every 10 s |
| Disasters | Earthquakes, tsunami forecasts and earthquake early warnings in Japan; volcanoes, wildfires, storms and icebergs worldwide | P2P地震情報 (P2P Quake), NASA EONET | 10 s / 15 min |
| Space | Geomagnetic storms, solar wind, solar flares, moon phase, ISS passes, upcoming launches | NOAA, Launch Library 2 | 5 min / 1 h |
| Cyber | Vulnerabilities known to be exploited, submarine cable map | US CISA, TeleGeography (CC BY-NC-SA 3.0) | 3 h / 30 days |
| Rain (layer) | Worldwide rain radar | RainViewer | About 10 min |
| Social watch | X / TikTok / Discord, alert keywords | Each service's official API | See below |
| Alerts & favorites | Alerts for prices, aircraft, earthquakes, satellite passes, geomagnetic storms (Kp index) and disasters (by word). Also shown as Windows notifications, and active while minimized | The data above | Checked every 2 s |
| Map tools | Save 4K / 8K images, imagery detail, save an area in advance, measure distance, aurora forecast, save places | NOAA SWPC (aurora) | 10 min (aurora) |
| Settings | Language, accent color, units, effects, sounds, service used to open full songs | - | - |

## Terrain and imagery

When you zoom in, the app loads only the imagery and elevation detail the view needs. Terrain exaggeration fades as you approach the ground and is true to scale below about 50 km (unless you raise the slider above 12x).

| Area | Imagery | Approximate detail |
|---|---|---|
| Japan | Geospatial Information Authority of Japan (国土地理院) | 0.5 m |
| France, Spain, Netherlands, Switzerland, Austria, Czechia, Poland, Estonia, Hong Kong, Taiwan | IGN, PNOA, PDOK, swisstopo, basemap.at, ČÚZK, GUGiK, Maa-amet, 地政總署, 國土測繪中心 | 0.5 m |
| Northern Belgium, North Rhine-Westphalia (Germany), New South Wales and Queensland (Australia) | Digitaal Vlaanderen, Geobasis NRW, NSW Spatial Services, Queensland | 0.5 m |
| Tasmania (Australia) | theLIST (Land Tasmania) | 0.5 m |
| Denmark, Portugal, Hungary, Romania, Slovakia, Latvia, Lithuania, Croatia, Cyprus, Malta, Montenegro, Albania, Liechtenstein, Luxembourg, the rest of Germany and Belgium | [VersaTiles](https://versatiles.org/sources/) (public aerial photos of each country) | About 1 m |
| United States | USGS | 2 m |
| Everywhere else | Sentinel-2 cloudless 2024 (EOX, CC BY-NC-SA 4.0, contains modified Copernicus Sentinel data). Sentinel-2 from VersaTiles when EOX cannot be reached | 10 m (VersaTiles: about 20 m) |

- The imagery was captured in the past and is not live. Capture dates vary by place.
- Where only 10 m imagery exists, the picture is enlarged smoothly. This makes it easier to view but adds no detail that was not captured.
- EOX requires TLS 1.3, which Windows 10 cannot use. The app then switches to VersaTiles automatically.
- Saving in 4K (3840×2160) or 8K (7680×4320) works everywhere. This is the output size; the detail of the photos themselves is as listed above. Images are saved in `Pictures\WORLD MONITOR` with the imagery credits.
- On a slow connection, the app shows coarse imagery first and downloads fewer tiles at once. "Data saver" always works this way.
- "Save this area" downloads up to 1,000 tiles for the area on screen in advance. Saved areas can be viewed without a connection.
- Buildings appear flat within the photos, not as 3D models.
- Elevation: Terrain Tiles (AWS / Mapzen), and elevation tiles from the Geospatial Information Authority of Japan for Japan.
- Up to 2 GB of downloaded imagery is kept in `data\cache\tiles`; the oldest files are deleted first.

## Public cameras

| Type | Areas | Cameras (2026-12-31) |
|---|---|---|
| Live video | Taiwan, California, Minnesota, Iowa, Kansas, Delaware | 7,104 |
| Clips of a few seconds, renewed every few minutes | London | 889 |
| Still images | Spain, Oregon, Hong Kong, Singapore, Finland, Iceland, New Zealand, Kentucky, Nebraska, Colorado, Indiana and others | 10,235 |

- Video starts automatically when you select a camera. In the enlarged view, use the wheel to zoom into the video and drag to move around.
- If a video drops, the app reconnects by itself and shows a still image in the meantime.
- The video servers for Colorado and Indiana do not respond, so only stills are shown. Video returns automatically if they come back.
- In a test of 45 cameras from different places on 2026-12-31, 38 played video. The rest were offline at the source.
- How often a still image changes depends on the operator and can be several minutes.

## AI model rankings

- "Overall" is ordered by the Epoch AI Capabilities Index (ECI). The horizontal bands show the estimation error; the order of models whose bands overlap is not certain.
- Rankings by field, such as chat, come from user votes on LMArena. The top 100 are shown.
- The two measure different things, so they do not match.

## Music

| Label | Meaning |
|---|---|
| Full song | Songs published on Audius and the Internet Archive. They play to the end |
| 30 s preview | Commercial songs. Only the official preview plays in the app. "Full song ↗" opens search results on YouTube Music, Spotify or Apple Music in your browser |
| Radio | Live broadcasts from radio stations around the world |

## Languages

- Choose from the 284 languages and scripts that Windows knows. Country names come from Windows language data; leader names and news are fetched again in the chosen language (some languages have no news).
- Japanese and English are included in full. The main 152 items are included for Chinese (Simplified and Traditional), Korean, Spanish, French, German, Portuguese, Italian, Russian, Arabic, Hindi, Indonesian, Vietnamese, Thai, Turkish, Dutch, Polish and Ukrainian.
- The remaining text is machine-translated by MyMemory and saved in `data\lang`. Only the app's fixed interface text is sent. The free quota is about 5,000 characters a day, so a full language can take around two days. Text that cannot be translated is shown in English.
- None of the translations, including the bundled ones, has been checked by native speakers. The layout stays left-to-right even for languages such as Arabic.

## Real-time aircraft

- The app makes about one request per second. Three out of four go to the tracked aircraft or the area on screen, and the rest to other parts of the world.
- Aircraft move on every frame. Between measurements, positions are computed from speed, turn rate and climb rate; when a new measurement arrives, the difference is smoothed out over about 0.7 seconds.
- An aircraft flashes white when a measurement arrives. Aircraft without a measurement for 30 seconds or more are dimmed. The selected aircraft shows how many seconds ago it was measured.
- Measured on 2026-12-31 for about one minute:

| Target | Interval or age of measurements |
|---|---|
| Tracked aircraft | Every 1.4–1.5 s on average, 2.2 s at most |
| On screen with all of Japan in view | Median age 2.2 s (over a minute where receivers are sparse) |
| Off screen | Can be several minutes old |

Updates are slower with the whole globe in view because the area is so large. Zoom in on the region you want to follow in real time.

## Social watch

| Target | What you enter | What it does | What you need |
|---|---|---|---|
| X | Search words, `#tag`, `from:account` | Fetches new posts every 5 min | An X API Bearer Token (may cost money) |
| TikTok | `@account` or a video URL | Checks every 10 min whether it is public and whether the title changed | Nothing |
| Discord | Invite link | Server name, members, members online | Nothing |
| Discord | Channel ID | Fetches new messages about every 10 s | The token of a bot in a server you manage (enable Message Content Intent) |
| Alert keyword | A word | Sound and on-screen alert when it appears on X, Discord or in the news | Nothing |

Register tokens in the field at the bottom of the screen. They are encrypted with Windows DPAPI, so only the same Windows user can decrypt them. Do not publish the `data` folder: it holds your settings and tokens.

Private accounts, direct messages and servers you have not joined cannot be read.

## Limitations

- **Leaders**: where Wikidata is out of date, a predecessor is shown (Nepal, for example). Use the year of taking office as a guide.
- **Aircraft**: over oceans and other places without receivers, aircraft are missing or shown at estimated positions. OpenSky's anonymous quota is roughly 100 requests a day (about 8 hours); after that the app continues with adsb.fi and adsb.lol only until the next day. Routes are looked up from the flight number and can be wrong. If an aircraft is far off the route found, the route is not shown.
- **Ships**: only the area around the Baltic Sea, where the data is free.
- **Earthquake early warnings and tsunami**: the app checks every 10 seconds, so it is slower than real warning systems. Do not use it to decide whether to evacuate; follow the official authorities.
- **Satellites**: positions are computed from public orbital elements. High orbits, such as navigation and geostationary satellites, use a simplified model and are less accurate.
- **Cameras**: only cameras that their operators publish for the public. Unprotected private or company cameras are deliberately not included.
- **TV**: some channels do not play because the source is down or blocked in your region. "Official stream" means the stream and the channel's official site share a domain. Other URLs were registered by third parties, so check the rights yourself.
- **Satellite (cloud) imagery**: captured one to two days earlier.
- **Alerts**: work only while the app is running. Satellite passes are for the capital of the selected country.
- Many data sources assume personal, non-commercial use. Check their terms before you redistribute the app or use it commercially.

## Interface design

The colors and component shapes (Card, Badge, Button, Switch, BarList, AreaChart and others) are based on [Tremor](https://github.com/tremorlabs/tremor-npm) (Copyright Tremor Labs, Apache License 2.0) and redrawn with Direct2D. Tremor is a React component library that cannot be used directly from C++, so none of its code is included.
