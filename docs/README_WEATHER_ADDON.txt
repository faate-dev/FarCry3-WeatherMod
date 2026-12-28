====================================================================
  WEATHER & TIME CONTROL (RESHADE ADD-ON v1.0)
====================================================================

[ENGLISH]

What this add-on does:
- Adds a live Weather & Day/Night control panel inside ReShade's
  "Add-ons" tab (under "FC3 Weather Mod: Time & Weather Control")
  so you can customize rain frequency, storm intensity, day/night
  durations, and revert or tweak any of the mod's weather/time fixes
  in real time without restarting the game.
- Requires any of the 3 main Weather Mod v1.0 editions installed (all
  3 include the patched "bin\FC3_d3d11.dll" with live hot-reload).
- Not using ReShade? You can still copy ONLY "bin\WeatherMod.ini"
  into your "Far Cry 3\bin\" folder and edit it in Notepad. The DLL
  reloads your changes automatically every 0.25 seconds.

Main Features:
Tip: Ctrl+Click any slider to type an exact value.

1. Day / Night Cycle:
   - Live Game Clock (HH:MM:SS Day/Night + current speed) and world
     status readout (Open World / Paused / Cutscene).
   - 10 built-in Cycle Presets (Vanilla 4:1 ratios from 24/6 to 60/15,
     Balanced 1:1 ratios from 24/24 to 60/60, Mod Default 36/36, 1:1
     Real Speed 720/720, or Real Time PC Clock) without touching your
     rain settings.
   - Independent Day Duration (06:00-18:00) and Night Duration
     (18:00-06:00) sliders from 1 to 720 real minutes.
   - "Pass Time While Idle": disables Far Cry 3's vanilla behavior of
     freezing the clock whenever you stand still.
     Note: Ubisoft froze the sun while standing still to hide shadow
     stepping. With this ON, longer cycles (24/24, 36/36, 48/48,
     60/60, or 1:1) keep shadows smooth. If you prefer very fast
     cycles (1-10 min), uncheck this option.
   - "Persistent Time" (ON by default): keeps your current time of day
     when you die or reload a checkpoint instead of resetting it
     (automatically skipped during cutscenes/scripted overrides).
   - "Sync PC Clock (Experimental)": syncs Rook Island's clock 1:1
     with your Windows local time (optional bonus, minor quirks may
     happen around scripted mission time jumps or fast travel).
   - "Mini Clock HUD": optional compact clock and weather readout in
     the corner of the screen even when ReShade is closed.
   - "Save Cycle": save or delete your own custom Day/Night presets
     without affecting rain settings.

2. Rain & Weather:
   - Live Rain Intensity Bar (0-100%) and Phase Timer (MM:SS + Clear/
     Rain Min-Max window).
   - 9 built-in Rain Presets (Monsoon avg 15m, Frequent Tropical avg
     30m, Balanced avg 45m, Regular Tropical avg 72m, Occasional avg
     108m, Mod Default avg 144m / ~2 in-game days, Rare Showers avg
     180m, Long Tropical Storms 5-20m, and Auto-Match Cycle ~2
     in-game days). Mix any rain frequency with any day length.
   - Live sliders for Clear Min/Max (up to 720 min / 12 hours), Rain
     Min/Max (up to 180 min / 3 hours), and Transition (up to 60 min),
     with live Average Clear preview.
   - Runtime toggles:
     * Enable Custom Weather and Persistent Weather (stops rain from
       resetting on death or checkpoint reload).
     * Varied Rain (80/90/100%): randomly rolls between Normal Rain
       (50% at 80%), Heavy Rain (30% at 90%), and Tropical Storm with
       lightning and thunder (20% at 100%).
     * Random Rain on Load + Load Rain Chance (0-100%, default 10%):
       chance for it to already be raining when loading an open-world
       save (skipped in cutscenes).
   - "Save Rain": save or delete your own custom Rain presets without
     affecting Day/Night settings.

3. Debug / Live Controls (collapsed by default):
   - Instant weather triggers (Clear, Overcast, Rain, Heavy Storm,
     Reset Timer, Test Load Roll, Custom % + Fade seconds) and Weather
     Lock modes.
   - Live Force Time slider (00:00 - 23:59), Freeze Time toggle, and
     quick time jumps (06:00, 09:00, 12:00, 18:00, 22:00, 00:00).
   - CloudDome Control (Live Debug - Main Thread): inspect and test
     the game's real sky cloud dome live (toggle Render Sky Clouds,
     switch Cloud #0..N / Random and Storm #0..M textures safely on
     the main thread with optional Smooth Fade on Swap, override
     Cloud/Storm Blend including 0.50 Clear Sky, tune Drift Speed and
     Sky Angle, tweak advanced shader params, reset to vanilla, or
     save a snapshot to "bin\CloudDebugLog.txt").

4. Profiles & Auto-Save:
   - Custom presets save to "bin\WeatherPresets.ini" and your active
     setup auto-saves to "bin\WeatherMod.ini".

How to Install:
1. Requires ReShade 5.9+ or 6.x (32-bit DX11, "with full add-on
   support") installed into Far Cry 3's "bin" folder, plus any of the
   3 main Weather Mod v1.0 editions.
2. Copy the "bin" folder from here into your Far Cry 3 root folder
   (so "FC3_WM_1_Weather.addon" and "WeatherMod.ini" sit inside
   "Far Cry 3\bin\").
3. Launch Far Cry 3, open ReShade (K), go to the "Add-ons" tab,
   and expand "FC3 Weather Mod: Time & Weather Control".

How to Uninstall:
- Delete "bin\FC3_WM_1_Weather.addon" (and "bin\WeatherMod.ini" /
  "bin\WeatherPresets.ini") from "Far Cry 3\bin\". Weather and time
  return cleanly to the mod's default values.


====================================================================
[PORTUGUES (PT-BR)]

O que este add-on faz:
- Adiciona um painel ao vivo de Clima e Ciclo Dia/Noite dentro da aba
  "Add-ons" do ReShade (em "FC3 Weather Mod: Time & Weather
  Control") para customizar a frequencia da chuva, intensidade das
  tempestades, duracao do dia/noite e ate reverter qualquer fix do
  mod em tempo real, sem precisar reiniciar o jogo.
- Precisa de qualquer uma das 3 edicoes principais do Weather Mod v1.0
  instalada (todas ja vem com a "bin\FC3_d3d11.dll" com suporte ao
  vivo).
- Nao usa ReShade? Voce ainda pode copiar APENAS "bin\WeatherMod.ini"
  para a pasta "Far Cry 3\bin\" e editar no Bloco de Notas. A DLL
  recarrega suas mudancas automaticamente a cada 0,25 segundo.

Principais Recursos:
Dica: use Ctrl+Clique em qualquer slider para digitar um valor exato.

1. Day / Night Cycle (Ciclo Dia e Noite):
   - Relogio do jogo ao vivo (HH:MM:SS Dia/Noite + velocidade atual) e
     status do mundo (Open World / Paused / Cutscene).
   - 10 presets prontos de ciclo (proporcao 4:1 do vanilla de 24/6 ate
     60/15, 1:1 balanceada de 24/24 ate 60/60, Mod Default 36/36,
     Velocidade Real 1:1 720/720 ou Relogio do PC) sem mexer na chuva.
   - Sliders independentes de Duracao do Dia (06:00-18:00) e da Noite
     (18:00-06:00) de 1 ate 720 minutos reais.
   - "Pass Time While Idle": desativa o comportamento original do Far
     Cry 3 que congela o relogio sempre que voce fica parado.
     Nota: a Ubisoft travava o sol parado para esconder "degraus" na
     atualizacao das sombras. Com isso ligado, ciclos mais longos
     (24/24, 36/36, 48/48, 60/60 ou 1:1) deixam as sombras suaves. Se
     quiser ciclos muito curtos (1-10 min), desmarque essa opcao.
   - "Persistent Time" (ligado por padrao): mantem o horario atual ao
     morrer ou recarregar checkpoint em vez de resetar o relogio
     (ignorado automaticamente em cutscenes/missoes com horario fixo).
   - "Sync PC Clock (Experimental)": sincroniza o relogio do jogo 1:1
     com o horario real do seu Windows (bonus opcional, pode dar
     pequenos desvios em cutscenes ou fast travel).
   - "Mini Clock HUD": mini relogio opcional no canto da tela mesmo
     com o ReShade fechado.
   - "Save Cycle": salve ou delete seus proprios presets de Dia/Noite
     sem afetar a chuva.

2. Rain & Weather (Chuva e Clima):
   - Barra de Intensidade de Chuva (0-100%) e Phase Timer (MM:SS +
     janela Clear/Rain).
   - 9 presets prontos de chuva (Monsoon media 15m, Frequent Tropical
     media 30m, Balanced media 45m, Regular Tropical media 72m,
     Occasional media 108m, Mod Default media 144m / ~2 dias no jogo,
     Rare Showers media 180m, Long Tropical Storms 5-20m e Auto-Match
     Cycle ~2 dias no jogo). Combine qualquer frequencia de chuva
     com qualquer duracao de dia.
   - Sliders ao vivo para Clear Min/Max (ate 720 min / 12 horas), Rain
     Min/Max (ate 180 min / 3 horas) e Transition (ate 60 min), com
     calculo ao vivo da media de ceu limpo.
   - Opcoes ao vivo:
     * Enable Custom Weather e Persistent Weather (impede a chuva de
       resetar e parar ao morrer ou recarregar checkpoint).
     * Varied Rain (80/90/100%): sorteia naturalmente entre Chuva
       Normal (50% em 80%), Chuva Forte (30% em 90%) e Tempestade com
       raios e trovoes (20% em 100%).
     * Random Rain on Load + Load Rain Chance (0-100%, padrao 10%):
       chance de ja carregar o save no mundo aberto chovendo (ignorado
       em cutscenes).
   - "Save Rain": salve ou delete seus proprios presets de chuva sem
     afetar o ciclo Dia/Noite.

3. Debug / Live Controls (recolhido por padrao):
   - Atalhos instantaneos para forcar clima (Clear, Overcast, Rain,
     Heavy Storm, Reset Timer, Test Load Roll, Custom % + Fade) e
     modos de Weather Lock.
   - Slider de Force Time ao vivo (00:00 - 23:59), Freeze Time e
     atalhos rapidos de horario (06:00, 09:00, 12:00, 18:00, 22:00,
     00:00).
   - CloudDome Control (Live Debug - Main Thread): inspecione e teste
     as nuvens reais do ceu ao vivo (ligue/desligue Render Sky
     Clouds, troque texturas Cloud #0..N / Random e Storm #0..M na
     thread principal com Smooth Fade opcional, ajuste o Cloud/Storm
     Blend incluindo ceu limpo em 0.50, velocidade do vento e angulo
     do ceu, parametros avancados do shader, reset para o vanilla ou
     salve um snapshot em "bin\CloudDebugLog.txt").

4. Perfis e Auto-Save:
   - Presets customizados salvam em "bin\WeatherPresets.ini" e a sua
     configuracao ativa salva automaticamente em "bin\WeatherMod.ini".

Como Instalar:
1. Precisa do ReShade 5.9+ ou 6.x (32-bit DX11, versao com suporte a
   add-ons) instalado na pasta "bin\" do Far Cry 3, alem de qualquer
   uma das 3 edicoes principais do Weather Mod v1.0.
2. Copie a pasta "bin" daqui para a pasta raiz do Far Cry 3
   (deixando "FC3_WM_1_Weather.addon" e "WeatherMod.ini" dentro de
   "Far Cry 3\bin\").
3. Abra o Far Cry 3, abra o ReShade (K), va na aba "Add-ons" e
   abra o painel "FC3 Weather Mod: Time & Weather Control".

Como Desinstalar:
- Apague "bin\FC3_WM_1_Weather.addon" (e "bin\WeatherMod.ini" /
  "bin\WeatherPresets.ini") da pasta "Far Cry 3\bin\". O clima e o
  tempo voltam para os valores padrao do mod.
====================================================================
