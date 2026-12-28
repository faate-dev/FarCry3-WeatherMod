====================================================================
  HUD & VISUAL EFFECTS CONTROL (RESHADE ADD-ON v1.0)
====================================================================

[ENGLISH]

What this add-on does:
- Adds a native HUD, Weapon Holster, Flashlight & Visual Effects control
  panel inside ReShade's "Add-ons" tab (under "FC3 Weather Mod: HUD,
  Holster, Flashlight & Effects") so you can hide the gameplay HUD while
  keeping Pause, Map, Shop, Crafting, Skills, and the Weapon Wheel
  usable, holster and lock Jason's weapon away (empty hands) anytime,
  toggle Jason's native player flashlight anywhere outdoors or in caves,
  remove the camera wallhack silhouette/icons, and toggle 13 individual
  D3D11 visual effect layers live in-game (no external ShaderToggler
  needed).
- Works on ALL 3 editions (Weather Only, Vanilla Plus, Overhaul) AND
  even on 100% Vanilla Far Cry 3 (DX11 v1.06).

Main Features:
1. Quick Presets:
   - Vanilla (All On): restores full HUD and all visual effects.
   - Clean World (No Shimmer): keeps HUD visible while removing
     blinking loot, plant, and corpse highlights.
   - Realistic Combat: disables shimmer, camera wallhack outlines,
     white bullet tracers, arrow trails, and sprint/slide lens
     distortion.
   - Zero-HUD Cinematic: hides gameplay HUD natively plus shimmer,
     low-health blood vignette, and camera water droplets.

2. Master Gameplay HUD:
   - Hides gameplay HUD sub-elements natively while keeping menus
     working normally.
   - "Keep Menus Visible (Pause / Map / Shop)" (ON by default): keeps
     Pause, World Map, Shop, Crafting, and Skills visible while the
     HUD is hidden. Uncheck it if you want the HUD toggle to hide
     menus as well (never affects the Main Menu).
   - "Keep Weapon Wheel Visible (LB / 1-0)" (ON by default): keeps the
     Weapon & Syringe Wheel openable on the first press (LB on
     controller, hold 1-0 on keyboard) while all other HUD stays
     hidden.
   - "Hide HUD on Startup": optionally starts every loaded save with
     gameplay HUD hidden.

3. Manual Flashlight Control:
   - Toggles Far Cry 3's genuine attached player headlight spotlight
     and original click ON/OFF sound effects anywhere outdoors at night
     or indoors, instead of only inside dark caves.
   - Live toggle button + 3 modes: Auto (Vanilla), Force ON (Anywhere),
     and Force OFF (Even in Caves).
   - "Manual-Only Mode": disables automatic flashlight activation inside
     dark caves so the flashlight only turns on when you toggle it.
   - "Reset to Auto on Save Load" (ON by default): returns to Auto mode
     whenever you load a save or return to the Main Menu.
   - Dedicated Keyboard (default Alt + F) and Controller (default None)
     shortcuts with independent Tap / Hold timers right under the Master
     HUD bind.

4. Weapon Holster Control (No Hands):
   - Smoothly holsters Jason's weapon using Far Cry 3's native No-Weapon
     lock so your hands stay empty while walking, sprinting, climbing,
     looting, opening doors, or exiting vehicles (without auto-drawing
     your weapon until you press the toggle again).
   - Camera (Z) still works normally while holstered, and official Safe
     Zones are automatically respected.
   - "Hide Center Dot While Holstered" (ON by default): hides the center
     reticle dot automatically while empty-handed (matches Safe Zones
     cleanly without affecting stealth takedowns, prompts, or Camera).
   - "Reset Holster on Save Load" (ON by default): unlocks back to
     normal armed mode when loading a save or returning to the Main
     Menu.
   - Dedicated Keyboard (default H) and Controller (default None)
     shortcuts with independent Tap / Hold timers.

5. Separate Keyboard & Controller Bindings (with Tap / Hold):
   - Dedicated "Keyboard" and "Controller" tabs for Master Gameplay HUD,
     Manual Flashlight, Weapon Holster, and all 15 visual/tagging
     toggles.
   - Click any capture box and press a key/combo (e.g. Alt + H) or
     controller button/combo (e.g. A, D-Pad Down, LB + RB, LS + RS).
     Right-click or Backspace clears to None, click again to cancel.
   - Individual Tap / Hold slider (0.00 s to 5.00 s, or Ctrl+Click to
     type up to 10.00 s) on BOTH tabs for every item: 0.00 s triggers
     on an instant tap, while raising it (e.g. 0.35 s or 3.00 s) lets you
     hold a shared gameplay button without interfering with normal
     taps.
   - Controller default is None so D-Pad Down stays free for quick
     syringe (if you want to dedicate a controller button to shortcuts,
     you can block it from the game in Add-on 5 - Controller & Aim
     Assist).

6. 13 Built-In D3D11 Visual Effects + 2 Native Camera Tagging Toggles:
   - World & Combat Immersion: Body / Object Shimmer, Crosshair /
     Minimap / Prompts, Screen FX (Blood), Screen FX (Water), Bullet
     Tracers, Arrow / Throwables Trails, Lens Distortion (Sliding),
     Camera Wallhack (Tag Outlines, removes through-wall glowing enemy
     silhouettes while keeping tagging XP, minimap markers, and
     overhead icons), and Camera Tag Icons (Overhead, hides floating
     icons above tagged enemies and animals).
   - Post-Processing Shaders: Bloom, ADS Depth of Field (DOF), Lens
     Flares, Sun Shafts (Off), Ambient Occlusion, and Post
     Anti-Aliasing.

7. Auto-Save:
   - Automatically saves all bindings, hold timers, and toggles to
     "bin\HudMod.ini".

How to Install:
1. Requires ReShade 5.9+ or 6.x (32-bit DX11, "with full add-on
   support") installed into Far Cry 3's "bin" folder.
2. Copy the "bin" folder from here into your Far Cry 3 root folder
   (so "FC3_WM_6_HUD.addon" and "HudMod.ini" sit inside
   "Far Cry 3\bin\").
3. Launch Far Cry 3, open ReShade (K), go to the "Add-ons" tab,
   and expand "FC3 Weather Mod: HUD, Holster, Flashlight & Effects".

How to Uninstall:
- Delete "bin\FC3_WM_6_HUD.addon" (and "bin\HudMod.ini") from
  "Far Cry 3\bin\". Everything returns cleanly to your game defaults.


====================================================================
[PORTUGUES (PT-BR)]

O que este add-on faz:
- Adiciona um painel nativo de HUD, Coldre (Maos Vazias), Lanterna e
  Efeitos Visuais dentro da aba "Add-ons" do ReShade (em "FC3 Weather
  Mod: HUD, Holster, Flashlight & Effects") para esconder o HUD de
  gameplay mantendo Pause, Mapa, Loja, Crafting, Skills e a Roda de
  Armas funcionando, guardar e travar a arma do Jason (sem armas na mao)
  a qualquer momento, ligar/desligar a lanterna original do personagem
  em qualquer lugar, tirar o wallhack e icones da camera, alem de
  desligar 13 camadas de efeitos D3D11 ao vivo (sem precisar de
  ShaderToggler externo).
- Funciona nas 3 edicoes do mod (Weather Only, Vanilla Plus, Overhaul)
  e ate no Far Cry 3 100% Vanilla (DX11 v1.06).

Principais Recursos:
1. Quick Presets:
   - Vanilla (All On): restaura todo o HUD e efeitos originais.
   - Clean World (No Shimmer): mantem o HUD e remove apenas o brilho
     piscante de corpos, caixas de loot e plantas.
   - Realistic Combat: desliga brilho piscante, wallhack da camera,
     tracantes brancos, rastros de flechas e distorcao de lente ao
     deslizar.
   - Zero-HUD Cinematic: esconde o HUD nativamente junto com brilho
     piscante, sangue e gotas de agua na lente.

2. Master Gameplay HUD:
   - Esconde os elementos de HUD durante o gameplay mantendo os menus
     funcionando normalmente.
   - "Keep Menus Visible (Pause / Map / Shop)" (ligado por padrao):
     mantem Pause, Mapa, Loja, Crafting e Skills visiveis enquanto o
     HUD estiver oculto. Desmarque caso queira esconder os menus junto
     com o HUD (nunca oculta o Menu Principal).
   - "Keep Weapon Wheel Visible (LB / 1-0)" (ligado por padrao):
     mantem a roda de armas e seringas abrindo de primeira (LB no
     controle, segurar 1-0 no teclado) mesmo com o HUD oculto.
   - "Hide HUD on Startup": opcionalmente inicia cada save carregado
     com o HUD de gameplay escondido.

3. Controle Manual da Lanterna (Manual Flashlight Control):
   - Liga e desliga a lanterna original do Jason (com o feixe real e
     os sons de clique originais) em qualquer lugar do mapa, de noite
     ao ar livre ou em cavernas.
   - Botao instantaneo + 3 modos: Auto (Vanilla), Force ON (Anywhere)
     e Force OFF (Even in Caves).
   - "Manual-Only Mode": desativa o ligamento automatico em cavernas
     para a lanterna so acender quando voce apertar o atalho.
   - "Reset to Auto on Save Load" (ligado por padrao): volta ao modo
     Auto ao carregar um save ou sair para o menu.
   - Atalhos dedicados no Teclado (padrao Alt + F) e Controle (padrao
     None) com slider Tap / Hold logo abaixo do atalho do HUD.

4. Controle de Coldre / Sem Armas na Mao (Weapon Holster Control):
   - Guarda a arma do Jason com a animacao oficial do jogo e ativa a
     trava nativa de maos vazias para ele nao sacar a arma sozinho ao
     andar, correr, escalar, saquear, abrir portas ou sair de veiculos
     (fica travado ate voce apertar o atalho novamente).
   - A Camera (Z) continua funcionando normalmente com as armas
     guardadas, e as Safe Zones oficiais do jogo sao respeitadas.
   - "Hide Center Dot While Holstered" (ligado por padrao): esconde o
     ponto central da mira automaticamente enquanto a arma estiver
     guardada (igual nas Safe Zones, sem afetar takedowns stealth,
     interacoes ou a Camera).
   - "Reset Holster on Save Load" (ligado por padrao): volta ao modo
     armado normal ao carregar um save ou sair para o menu.
   - Atalhos dedicados no Teclado (padrao H) e Controle (padrao None)
     com slider Tap / Hold.

5. Atalhos Separados para Teclado e Controle (com Tap / Hold):
   - Abas dedicadas "Keyboard" e "Controller" para o Toggle do HUD,
     Lanterna Manual, Coldre (Weapon Holster) e todos os 15 toggles
     visuais/camera.
   - Clique em qualquer caixa de captura e aperte uma tecla/combo (ex:
     Alt + H) ou botao/combo do controle (ex: A, D-Pad Down, LB + RB,
     LS + RS). Botao direito ou Backspace limpa para None, clicar de
     novo cancela.
   - Slider "Tap / Hold" individual (0.00 s ate 5.00 s, ou Ctrl+Clique
     para digitar ate 10.00 s) nas duas abas para cada item: 0.00 s
     ativa no toque rapido, e subir o tempo (ex: 0.35 s ou 3.00 s)
     permite segurar um botao comum sem atrapalhar o uso normal no
     jogo.
   - O atalho de controle vem como None por padrao para manter o D-Pad
     Baixo livre para a seringa rapida (se quiser dedicar um botao do
     controle so para atalhos, voce pode bloquea-lo no jogo pelo
     Add-on 5 - Controller & Aim Assist).

6. 13 Camadas de Efeitos D3D11 + 2 Toggles Nativos de Tag da Camera:
   - World & Combat Immersion: Body / Object Shimmer, Crosshair /
     Minimap / Prompts, Screen FX (Blood), Screen FX (Water), Bullet
     Tracers, Arrow / Throwables Trails, Lens Distortion (Sliding),
     Camera Wallhack (Tag Outlines, remove a silhueta brilhante dos
     inimigos marcados atraves das paredes mantendo XP, radar no
     minimapa e icones acima da cabeca) e Camera Tag Icons (Overhead,
     oculta os icones flutuantes acima de inimigos e animais marcados).
   - Post-Processing Shaders: Bloom, ADS Depth of Field (DOF), Lens
     Flares, Sun Shafts (Off), Ambient Occlusion e Post Anti-Aliasing.

7. Auto-Save:
   - Salva automaticamente todos os atalhos, tempos de hold e opcoes
     em "bin\HudMod.ini".

Como Instalar:
1. Precisa do ReShade 5.9+ ou 6.x (32-bit DX11, versao com suporte a
   add-ons) instalado na pasta "bin\" do Far Cry 3.
2. Copie a pasta "bin" daqui para a pasta raiz do Far Cry 3
   (deixando "FC3_WM_6_HUD.addon" e "HudMod.ini" dentro de
   "Far Cry 3\bin\").
3. Abra o Far Cry 3, abra o ReShade (K), va na aba "Add-ons" e
   abra o painel "FC3 Weather Mod: HUD, Holster, Flashlight & Effects".

Como Desinstalar:
- Apague "bin\FC3_WM_6_HUD.addon" (e "bin\HudMod.ini") da pasta
  "Far Cry 3\bin\". Tudo volta para os padroes do jogo.
====================================================================
