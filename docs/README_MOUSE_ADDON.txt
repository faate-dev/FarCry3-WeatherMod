====================================================================
  MOUSE SENSITIVITY & RAW INPUT CONTROL (RESHADE ADD-ON v1.0)
====================================================================

[ENGLISH]

What this add-on does:
- Adds a dedicated Mouse Sensitivity & Raw Input panel inside
  ReShade's "Add-ons" tab (under "FC3 Weather Mod: Mouse & Raw
  Input") that fixes Far Cry 3's two biggest PC mouse annoyances:
  1. Separates Mouse Sensitivity 100% from Controller Sensitivity (in
     the base game, the in-game "Look Sensitivity" slider changes BOTH
     mouse and controller at the same time). Once enabled, FC3's
     in-game Look Sensitivity slider affects Controller ONLY, and
     your menu, inventory, and map cursors stay completely untouched.
  2. Gives modern high-DPI mice (1600 / 3200 / 6400+ DPI) an ultra-
     fine logarithmic sensitivity slider that goes far lower than the
     game's minimum setting, without editing GamerProfile.xml by hand.
- Works on ALL 3 editions (Weather Only, Vanilla Plus, Overhaul) AND
  even on 100% Vanilla Far Cry 3 (DX11 v1.06).

Main Features:
Tip: Ctrl+Click any slider to type an exact value.

1. Dedicated Mouse Sensitivity (Decoupled from Controller):
   - Logarithmic Mouse Sensitivity slider (0.010 to 2.000, Ctrl+Click
     to type any exact value up to 5.000) with extra fine control for
     high-DPI mice, plus a 1-click "Sync from Game" helper.
   - Independent ADS (Aiming) Sensitivity multiplier (0.10x to 2.00x).
   - Independent Vertical (Y-Axis) Ratio (0.25x to 2.00x).
   - Mouse-only Invert X / Invert Y checkboxes (never flips controller).

2. Raw Input & Consistency:
   - Force Raw Input (ON by default): disables Far Cry 3's mouse
     smoothing live and lifts the vanilla flick-speed limit that causes
     negative mouse acceleration on fast swipes. Works even on Vanilla
     / Weather Mod Only (Edition 3).
   - Keep Sensitivity Consistent Across FOV (ON by default): disables
     Far Cry 3's native FOV-based mouse scaling so changing your World
     FOV never speeds up or slows down your Hipfire sensitivity.

3. Optional Advanced Section (collapsed by default):
   - Enter your Mouse DPI (with quick 400 / 800 / 1600 / 3200 buttons)
     to see your live Hipfire & ADS cm/360 and in/360, or type a target
     cm/360 directly and click "Apply cm/360".
   - Choose your ADS Scaling Mode: Native FC3 (Default), Uniform /
     Focal-Length (0% Monitor Distance for consistent feel across iron
     sights, red dots, and sniper scopes), or 1:1 (Same cm/360 as
     Hipfire).

4. Profiles & Auto-Save:
   - Includes 6 quick presets tuned for common DPIs + save or delete
     your own profiles in "bin\MousePresets.ini". Your active setup
     auto-saves to "bin\MouseMod.ini".

How to Install:
1. Requires ReShade 5.9+ or 6.x (32-bit DX11, "with full add-on
   support") installed into Far Cry 3's "bin" folder.
2. Copy the "bin" folder from here into your Far Cry 3 root folder
   (so "FC3_WM_4_Mouse.addon" and "MouseMod.ini" sit inside
   "Far Cry 3\bin\").
3. Launch Far Cry 3, open ReShade (K), go to the "Add-ons" tab,
   and expand "FC3 Weather Mod: Mouse & Raw Input".

How to Uninstall:
- Delete "bin\FC3_WM_4_Mouse.addon" (and "bin\MouseMod.ini" /
  "bin\MousePresets.ini") from "Far Cry 3\bin\". Everything returns
  cleanly to your game defaults.


====================================================================
[PORTUGUES (PT-BR)]

O que este add-on faz:
- Adiciona um painel dedicado de Mouse & Raw Input dentro da aba
  "Add-ons" do ReShade (em "FC3 Weather Mod: Mouse & Raw Input")
  para resolver os 2 maiores problemas do mouse no Far Cry 3 de PC:
  1. Separa 100% a sensibilidade do Mouse da sensibilidade do Controle
     (no jogo base, o slider "Look Sensitivity" altera OS DOIS ao
     mesmo tempo). Com isso ligado, o slider do jogo passa a controlar
     SO o controle, e a velocidade do cursor nos menus, inventario e
     mapa continua 100% intacta.
  2. Da um slider logaritmico super fino para mouses modernos de DPI
     alto (1600 / 3200 / 6400+ DPI), chegando muito mais baixo do que
     o minimo do jogo sem precisar editar GamerProfile.xml na mao.
- Funciona nas 3 edicoes do mod (Weather Only, Vanilla Plus, Overhaul)
  e ate no Far Cry 3 100% Vanilla (DX11 v1.06).

Principais Recursos:
Dica: use Ctrl+Clique em qualquer slider para digitar um valor exato.

1. Sensibilidade Dedicada do Mouse (Separada do Controle):
   - Slider logaritmico de sensibilidade (0.010 a 2.000, Ctrl+Clique
     para digitar qualquer valor exato ate 5.000) com ajuste fino para
     mouses de DPI alto + botao "Sync from Game".
   - Multiplicador de sensibilidade ao mirar (ADS, 0.10x a 2.00x).
   - Proporcao Vertical (Eixo Y) independente (0.25x a 2.00x).
   - Invert X / Invert Y exclusivos para o mouse (nao inverte controle).

2. Raw Input e Consistencia:
   - Force Raw Input (ligado por padrao): desativa a suavizacao de
     mouse ao vivo e destrava o teto de velocidade do vanilla que
     causa aceleracao negativa em flicks rapidos. Funciona ate na
     Edicao 3 (Weather Mod Only).
   - Keep Sensitivity Consistent Across FOV (ligado por padrao): evita
     que mudar o World FOV deixe seu mouse mais rapido ou mais lento.

3. Secao Avancada Opcional (recolhida por padrao):
   - Informe o DPI do mouse (com atalhos 400 / 800 / 1600 / 3200) para
     ver seu cm/360 e in/360 ao vivo, ou digite um cm/360 alvo e
     clique em "Apply cm/360".
   - Escolha o modo de escala no ADS: Native FC3 (padrao), Uniform /
     Focal-Length (0% Monitor Distance, sensacao consistente em todas
     as miras e lunetas) ou 1:1 (mesmo cm/360 do Hipfire).

4. Perfis e Auto-Save:
   - Vem com 6 presets prontos para diferentes DPIs + salve ou delete
     seus perfis em "bin\MousePresets.ini". A configuracao ativa salva
     automaticamente em "bin\MouseMod.ini".

Como Instalar:
1. Precisa do ReShade 5.9+ ou 6.x (32-bit DX11, versao com suporte a
   add-ons) instalado na pasta "bin\" do Far Cry 3.
2. Copie a pasta "bin" daqui para a pasta raiz do Far Cry 3
   (deixando "FC3_WM_4_Mouse.addon" e "MouseMod.ini" dentro de
   "Far Cry 3\bin\").
3. Abra o Far Cry 3, abra o ReShade (K), va na aba "Add-ons" e
   abra o painel "FC3 Weather Mod: Mouse & Raw Input".

Como Desinstalar:
- Apague "bin\FC3_WM_4_Mouse.addon" (e "bin\MouseMod.ini" /
  "bin\MousePresets.ini") da pasta "Far Cry 3\bin\". Tudo volta para
  os padroes do jogo.
====================================================================
