====================================================================
  WEAPON & CAMERA FOV CONTROL (RESHADE ADD-ON v1.0)
====================================================================

[ENGLISH]

What this add-on does:
- Adds live Weapon FOV, World Camera FOV, and Camera Shake sliders
  inside ReShade's "Add-ons" tab (under "FC3 Weather Mod: Weapon
  FOV & Camera Shake") to customize how close or far ALL weapons sit
  in first-person, both in Hipfire and while Aiming Down Sights
  (ADS), without editing any XML files.
- Works on ALL 3 editions (Weather Only, Vanilla Plus, Overhaul) AND
  even on 100% Vanilla Far Cry 3 (DX11 v1.06).

Main Features:
Tip: Ctrl+Click any slider to type an exact value.

1. Custom Hipfire & Driving Weapon FOV (55 - 120 deg):
   - Pulls weapons closer (65-75 deg) or further back (90-105 deg)
     across every gun in the game, with live real-time preview as you
     drag the slider.
   - Leaves cutscenes, takedowns, and animations untouched.

2. Custom ADS Weapon FOV (Aim Down Sights):
   - Controls how far your gun and sight sit from the camera while
     aiming, WITHOUT breaking your scope/sight world zoom.
   - Two clean modes:
     * Offset from Each Gun's Default (Recommended): adds or subtracts
       degrees (-20 to +45 deg) relative to every weapon's natural ADS
       distance (great for pulling Red Dots, Reflex sights, and iron
       sights cleanly back from the screen).
     * Fixed ADS Weapon FOV: sets one exact ADS weapon FOV (25-110
       deg) across all non-scope sights.
   - Skip High-Zoom Sniper Scopes (ON by default): automatically keeps
     sniper scopes full-screen instead of shrinking them.

3. Live World Camera FOV (Native Game FOV, 55 - 130 deg):
   - Uses Far Cry 3's own native FOV scale in real time, 100% safe
     with ADS zoom, Sniper Scopes, Camera/Binoculars, and cutscenes.
   - Unlocks up to 130 deg (past the in-game menu's 110 deg cap).
     Leave OFF to keep your GamerProfile.xml / Video Menu setting.

4. Camera Shake & Weapon Firing Shake (Live Controls):
   - Quick presets: Zero Shake (0%), Subtle (30%), and Vanilla (100%).
   - Independent sliders (0 - 150%) for World Camera Shake, Weapon
     Camera Sway, Firing Visual Shake, and Firing Recoil Climb.

5. Profiles & Auto-Save:
   - Includes 8 built-in presets (including Vanilla FC3 65 deg and Mod
     Default / 90 deg Wide) + save or delete your own custom presets
     in "bin\WeaponFovPresets.ini".
   - Auto-saves your active setup to "bin\WeaponFovMod.ini".

How to Install:
1. Requires ReShade 5.9+ or 6.x (32-bit DX11, "with full add-on
   support") installed into Far Cry 3's "bin" folder.
2. Copy the "bin" folder from here into your Far Cry 3 root folder
   (so "FC3_WM_3_FOV.addon" and "WeaponFovMod.ini" sit inside
   "Far Cry 3\bin\").
3. Launch Far Cry 3, open ReShade (K), go to the "Add-ons" tab,
   and expand "FC3 Weather Mod: Weapon FOV & Camera Shake".

How to Uninstall:
- Delete "bin\FC3_WM_3_FOV.addon" (and "bin\WeaponFovMod.ini" /
  "bin\WeaponFovPresets.ini") from "Far Cry 3\bin\". Everything
  returns cleanly to your installed edition's defaults.


====================================================================
[PORTUGUES (PT-BR)]

O que este add-on faz:
- Adiciona sliders ao vivo de Weapon FOV, World Camera FOV e Camera
  Shake dentro da aba "Add-ons" do ReShade (em "FC3 Weather Mod:
  Weapon FOV & Camera Shake") para ajustar a distancia de TODAS as
  armas em primeira pessoa, tanto no Hipfire/dirigindo quanto ao
  mirar (ADS), sem precisar mexer em nenhum XML.
- Funciona nas 3 edicoes do mod (Weather Only, Vanilla Plus, Overhaul)
  e ate no Far Cry 3 100% Vanilla (DX11 v1.06).

Principais Recursos:
Dica: use Ctrl+Clique em qualquer slider para digitar um valor exato.

1. Custom Hipfire & Driving Weapon FOV (55 - 120 graus):
   - Deixa todas as armas mais perto (65-75) ou mais afastadas
     (90-105), com preview ao vivo na tela enquanto voce arrasta o
     slider.
   - Nao estraga cutscenes, takedowns nem animacoes.

2. Custom ADS Weapon FOV (Mira / Aim Down Sights):
   - Ajusta a distancia da arma e da mira na tela quando voce mira,
     SEM estragar o zoom real do mundo.
   - Dois modos limpos:
     * Offset from Each Gun's Default (Recomendado): soma ou reduz
       graus (-20 a +45) a partir do ADS natural de cada arma (otimo
       para afastar Red Dot, Reflex e mira de ferro da cara).
     * Fixed ADS Weapon FOV: define um valor fixo (25-110 graus) em
       todas as miras comuns.
   - Skip High-Zoom Sniper Scopes (ligado por padrao): protege
     automaticamente lunetas de sniper para nao encolherem na tela.

3. Live World Camera FOV (FOV Nativo do Jogo, 55 - 130 graus):
   - Ajusta o proprio FOV nativo do Far Cry 3 em tempo real, 100%
     natural e seguro com zoom de mira (ADS), lunetas de sniper,
     camera/binoculos e cutscenes.
   - Libera ate 130 graus (alem do limite de 110 do menu do jogo).
     Deixe desligado para manter a configuracao do menu do jogo.

4. Camera Shake & Weapon Firing Shake (Ao Vivo):
   - Presets rapidos: Zero Shake (0%), Subtle (30%) e Vanilla (100%).
   - Sliders independentes (0 a 150%) para World Camera Shake, Weapon
     Camera Sway, Firing Visual Shake e Firing Recoil Climb.

5. Perfis e Auto-Save:
   - Vem com 8 presets prontos (incluindo Vanilla FC3 65 graus e Mod
     Default / 90 graus) + salve ou delete os seus proprios em
     "bin\WeaponFovPresets.ini".
   - Salva automaticamente sua configuracao em "bin\WeaponFovMod.ini".

Como Instalar:
1. Precisa do ReShade 5.9+ ou 6.x (32-bit DX11, versao com suporte a
   add-ons) instalado na pasta "bin\" do Far Cry 3.
2. Copie a pasta "bin" daqui para a pasta raiz do Far Cry 3
   (deixando "FC3_WM_3_FOV.addon" e "WeaponFovMod.ini" dentro de
   "Far Cry 3\bin\").
3. Abra o Far Cry 3, abra o ReShade (K), va na aba "Add-ons" e
   abra o painel "FC3 Weather Mod: Weapon FOV & Camera Shake".

Como Desinstalar:
- Apague "bin\FC3_WM_3_FOV.addon" (e "bin\WeaponFovMod.ini" /
  "bin\WeaponFovPresets.ini") da pasta "Far Cry 3\bin\". Tudo volta
  para os padroes da sua edicao instalada.
====================================================================
