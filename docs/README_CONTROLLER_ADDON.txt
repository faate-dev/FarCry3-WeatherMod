====================================================================
  CONTROLLER & AIM ASSIST CONTROL (RESHADE ADD-ON v1.0)
====================================================================

[ENGLISH]

What this add-on does:
- Adds a complete Controller & Aim Assist control panel inside
  ReShade's "Add-ons" tab (under "FC3 Weather Mod: Controller &
  Aim Assist") so controller players can remove the KBM/Controller
  exclusive lock and customize Aim Assist, button remapping, stick
  sensitivity, deadzones, response curves, hair-triggers, and rumble
  live in-game.
- Works on ALL 3 editions (Weather Only, Vanilla Plus, Overhaul) AND
  even on 100% Vanilla Far Cry 3 (DX11 v1.06).

Main Features:
Tip: Ctrl+Click any slider to type an exact value.

1. Input Device (KBM / Controller Lock):
   - Removes Far Cry 3's exclusive Keyboard/Mouse vs Controller lock
     ("Unlock Both" lets Mouse, Keyboard, and Controller work at the
     same time).
   - One-click "Keyboard Lock / HUD" and "Controller Lock / HUD"
     buttons to switch active input lock and on-screen button prompts
     instantly without opening the in-game Options menu.

2. Aim Assist (All 4 Difficulties):
   - Live Difficulty and Aim Assist status readout right inside this
     section.
   - "Apply to All Difficulties": forces identical Aim Assist across
     Adventurer, Survivor, Warrior, and Master (in vanilla Far Cry 3,
     Aim Assist changes per difficulty and is reduced or disabled on
     harder modes).
   - 6 built-in Aim Presets:
     * Vanilla (default per difficulty)
     * Off (100% raw manual aim)
     * Modern FPS (sticky tracking only, no automatic LT snap)
     * Subtle (50% balanced assist)
     * Normal Unified (brings Normal's aim assist into Warrior/Master)
     * Casual / Strong Unified
   - Live sliders for Snap Strength, Snap Detection Zone, Lock-On
     Follow/Fade times, Sticky Tracking Strength, Right-Stick Slowdown
     on Target, and Assist Max Range (5-300 m).
   - "Save Aim": save or delete your own custom Aim Assist presets
     without affecting button bindings.

3. Button Rebinding (XInput):
   - Live controller button monitor right inside this section.
   - 6 built-in Layout Presets (+ your own custom saved layouts):
     Default, Block D-Pad Down, Tactical (B <-> RS), Tactical + Block
     D-Pad Down, Classic Triggers (LB/RB <-> LT/RT), and Bumper Jumper
     (A <-> LB).
   - Interactive capture table for all 16 controller inputs (A, B, X,
     Y, LB, RB, LT, RT, LS, RS, D-Pad, Back, Start): click any box and
     press a button to remap, right-click to reset to Vanilla, or press
     Backspace (or use "...") to block any input from the game (ideal
     for dedicating a button to HUD or effect shortcuts).
   - "Bypass in Pause / Menus": automatically restores the original
     controls inside Pause, Map, Shop, and Crafting menus so gameplay
     remaps never break menu navigation.
   - "Save Layout": save or delete your own custom button layouts
     without affecting Aim Assist.

4. Sticks, Triggers & Rumble (collapsed by default):
   - Independent Controller Look Sensitivity (0.15x to 3.00x Overall,
     Vertical Y-Axis Ratio, and ADS Multiplier) that affects ONLY the
     Right Stick, with zero effect on Mouse, movement, or menus.
   - Live Stick & Trigger readout, independent Left/Right Stick
     Deadzones (0-40%), Right-Stick Response Curve (Linear to
     Exponential), Southpaw Stick Swap, Hair-Trigger mode (instant
     LT/RT), Rumble Intensity (0-100%), and optional Engine Stick
     Acceleration overrides.

5. Profiles & Auto-Save:
   - Custom presets save to "bin\ControllerPresets.ini" and your active
     setup auto-saves to "bin\ControllerMod.ini".

How to Install:
1. Requires ReShade 5.9+ or 6.x (32-bit DX11, "with full add-on
   support") installed into Far Cry 3's "bin" folder.
2. Copy the "bin" folder from here into your Far Cry 3 root folder
   (so "FC3_WM_5_Controller.addon" and "ControllerMod.ini" sit inside
   "Far Cry 3\bin\").
3. Launch Far Cry 3, open ReShade (K), go to the "Add-ons" tab,
   and expand "FC3 Weather Mod: Controller & Aim Assist".

How to Uninstall:
- Delete "bin\FC3_WM_5_Controller.addon" (and "bin\ControllerMod.ini" /
  "bin\ControllerPresets.ini") from "Far Cry 3\bin\". Everything
  returns cleanly to your game defaults.


====================================================================
[PORTUGUES (PT-BR)]

O que este add-on faz:
- Adiciona um painel completo de Controle e Aim Assist dentro da aba
  "Add-ons" do ReShade (em "FC3 Weather Mod: Controller & Aim
  Assist") para remover a trava exclusiva entre Teclado/Mouse e
  Controle e ajustar Aim Assist, remapeamento de botoes, sensibilidade
  do analogico, deadzone, curva de resposta, hair-trigger e vibracao
  ao vivo dentro do jogo.
- Funciona nas 3 edicoes do mod (Weather Only, Vanilla Plus, Overhaul)
  e ate no Far Cry 3 100% Vanilla (DX11 v1.06).

Principais Recursos:
Dica: use Ctrl+Clique em qualquer slider para digitar um valor exato.

1. Input Device (KBM / Controller Lock):
   - Remove a trava exclusiva entre Teclado/Mouse e Controle do Far
     Cry 3 ("Unlock Both" permite usar os dois ao mesmo tempo).
   - Botoes rapidos "Keyboard Lock / HUD" e "Controller Lock / HUD"
     para alternar o lock e os icones de botoes na tela na hora, sem
     precisar ir no menu de opcoes do jogo.

2. Aim Assist (Todas as 4 Dificuldades):
   - Leitura ao vivo da dificuldade ativa e status do Aim Assist.
   - "Apply to All Difficulties": aplica o mesmo Aim Assist nas 4
     dificuldades (no Far Cry 3 original a forca muda por dificuldade
     e diminui ou desliga nos modos mais dificeis).
   - 6 presets prontos de Aim Assist:
     * Vanilla (padrao do jogo por dificuldade)
     * Off (100% manual / Raw Aim)
     * Modern FPS (desliga o puxao automatico do LT e mantem so o
       Sticky Tracking suave estilo FPS moderno)
     * Subtle (assistencia leve de 50%)
     * Normal Unified (traz o Aim Assist do Normal pro Guerreiro/Mestre)
     * Casual / Strong Unified
   - Sliders ao vivo para forca e zona do Snap (LT), tempo de trava,
     Sticky Tracking, desaceleracao no alvo e alcance maximo (5-300 m).
   - "Save Aim": salve ou delete seus proprios presets de Aim Assist
     sem alterar seus botoes.

3. Button Rebinding (Remapeamento XInput):
   - Monitor ao vivo dos botoes apertados direto nessa secao.
   - 6 layouts prontos (+ seus layouts customizados): Default, Block
     D-Pad Down, Tactical (B <-> RS), Tactical + Block D-Pad Down,
     Classic Triggers (LB/RB <-> LT/RT) e Bumper Jumper (A <-> LB).
   - Tabela interativa com todos os 16 comandos (A, B, X, Y, LB, RB,
     LT, RT, LS, RS, D-Pad, Back, Start): clique na caixa e aperte o
     botao no controle para remapear, botao direito volta pro Vanilla e
     Backspace (ou "...") bloqueia qualquer botao do jogo (otimo para
     dedicar um botao a atalhos de HUD ou efeitos).
   - "Bypass in Pause / Menus": restaura automaticamente as binds
     originais dentro de Pause, Mapa, Loja e Crafting para nao
     atrapalhar a navegacao nos menus.
   - "Save Layout": salve ou delete seus proprios layouts de botoes
     sem alterar o Aim Assist.

4. Sticks, Triggers & Rumble (recolhido por padrao):
   - Sensibilidade da Camera do Controle independente (0.15x a 3.00x
     Geral, Proporcao Vertical Y e Multiplicador ADS) que mexe APENAS
     no analogico direito, com zero efeito no Mouse, no movimento ou nos
     menus.
   - Leitura ao vivo dos analogicos/gatilhos, deadzone independente
     (0-40%), curva de resposta da mira, troca de analogicos
     (Southpaw), Hair-Trigger (LT/RT instantaneo), intensidade da
     vibracao (0-100%) e aceleracao do analogico.

5. Perfis e Auto-Save:
   - Presets customizados salvam em "bin\ControllerPresets.ini" e a sua
     configuracao ativa salva automaticamente em "bin\ControllerMod.ini".

Como Instalar:
1. Precisa do ReShade 5.9+ ou 6.x (32-bit DX11, versao com suporte a
   add-ons) instalado na pasta "bin\" do Far Cry 3.
2. Copie a pasta "bin" daqui para a pasta raiz do Far Cry 3
   (deixando "FC3_WM_5_Controller.addon" e "ControllerMod.ini" dentro
   de "Far Cry 3\bin\").
3. Abra o Far Cry 3, abra o ReShade (K), va na aba "Add-ons" e
   abra o painel "FC3 Weather Mod: Controller & Aim Assist".

Como Desinstalar:
- Apague "bin\FC3_WM_5_Controller.addon" (e "bin\ControllerMod.ini" /
  "bin\ControllerPresets.ini") da pasta "Far Cry 3\bin\". Tudo volta
  para os padroes do jogo.
====================================================================
