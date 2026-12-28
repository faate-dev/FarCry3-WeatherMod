====================================================================
  GRAPHICS & PERFORMANCE CONTROL (RESHADE ADD-ON v1.0)
====================================================================

[ENGLISH]

What this add-on does:
- Adds a live Graphics & Performance panel inside ReShade's "Add-ons"
  tab (under "FC3 Weather Mod: Graphics & Performance") with real-
  time controls for CPU Affinity, D3D11 Multithreaded Rendering,
  Anti-Aliasing & Post-FX, LOD & Draw Distance, Cascaded Shadows, and
  Ambient Occlusion, without editing XML files or restarting the game.
- Works on ALL 3 editions (Weather Only, Vanilla Plus, Overhaul) AND
  even on 100% Vanilla Far Cry 3 (DX11 v1.06).

Main Features:
Tip: Ctrl+Click any slider to type an exact value.

1. CPU Affinity, Stability & Startup:
   - Live CPU core/thread topology readout (including Intel P-Core
     detection), active affinity mask, and 4GB Large Address Aware
     (LAA) status indicator.
   - Native Windows CPU Affinity modes applied automatically on launch
     and live in-game:
     * Default (All Threads): default setting.
     * 4 Physical Cores (Recommended): pins Far Cry 3 to the first
       4 physical cores (0-3) for the most consistent Dunia engine
       frame pacing (prioritizes P-Cores on Intel hybrid CPUs).
     * 4 Physical Cores (Skip Core 0), Physical Cores Only, Physical
       Cores (Skip Core 0), 6 Physical Cores (Skip Core 0), Even
       Threads, Odd Threads, or Custom Thread Mask.
   - Process Priority selector (Normal / Above Normal / High).
   - Live D3D11 Multithreaded Rendering toggle (switches the engine's
     deferred D3D11 command list path on or off live in-game without
     restarting, while preserving your GamerProfile.xml value until
     you change it).
   - Skip Intro Videos (-skipintro): native toggle that bypasses the
     Ubisoft / AMD / Havok startup splash videos and boots straight
     into the Main Menu automatically on launch when saved.
   - Live Engine Memory Monitor (32-bit RAM / VAS / VRAM): tracks
     Far Cry 3's true 32-bit Virtual Address Space ceiling (2048 MB
     without LAA vs 4096 MB with 4GB LAA), Physical RAM, Private
     Commit, Largest Contiguous Free Block (fragmentation warning),
     DX11 GPU VRAM usage, and session peaks (with Reset Peaks button
     and an optional compact On-Screen Memory HUD in ReShade's OSD
     for testing high LOD / Shadow Map settings while playing).

2. Anti-Aliasing & Post-FX:
   - Native FXAA Level (Off / Standard / High) that works even when
     in-game PostFX is set to Low (and can stack with MSAA).
   - Live Alpha-to-Coverage (MSAA) control for foliage edges (In-Game
     Default / Off / Standard / Enhanced).
   - Independent toggles for Gameplay DOF, Cinematic DOF, Motion Blur,
     and Water Reflections.

3. LOD & Draw Distance:
   - Quick buttons for Vanilla LOD and Mod Default LOD (extended draw
     distance).
   - Live sliders for Object Detail (LOD), Object Draw Distance
     (KillLodScale), Tree Detail, Vegetation Detail, Terrain Detail,
     and Terrain Detail Distance (100 - 1500 m).
   - Toggles to disable screen-door Object and Vegetation Dithering.

4. Shadows & Quality:
   - Quick presets: Balanced (3072), Ultra Sharp (4096), and Vanilla
     Ultra (2048).
   - Cascaded Shadow Map Resolution (1024 / 1364 / 2048 / 3072 / 4096),
     Soft Shadows (PCF), PCSS, Dynamic Cascade Fit (SDSM), and High-End
     Shadow Blur.
   - Distant Foliage Anti-Flicker controls (Solid LOD on Far Cascade,
     Leaf Single Slice, Tree Leaf Shadow Distance, Min Shadow Size
     filters), Near/Mid/Far Cascade distances, and Advanced depth bias
     sliders.

5. Ambient Occlusion (SSAO / HBAO / HDAO):
   - Quick presets: Off, HBAO Clean (tightened contact shadows with
     strongly reduced black halos), HBAO Subtle, HDAO Clean, and
     Vanilla HBAO.
   - Live AO Method selector (Off, SSAO, HBAO PS/CS, HDAO PS/CS/Blur),
     AO Max Distance (20 - 200 m), and live HBAO/HDAO & SSAO sliders
     (Radius, Strength, Max Pixel Radius, Angle Bias).

6. Profiles & Auto-Save:
   - Save or load custom graphics profiles in "bin\GraphicsPresets.ini".
     your active setup auto-saves to "bin\GraphicsMod.ini".

How to Install:
1. Requires ReShade 5.9+ or 6.x (32-bit DX11, "with full add-on
   support") installed into Far Cry 3's "bin" folder.
2. Copy the "bin" folder from here into your Far Cry 3 root folder
   (so "FC3_WM_2_Graphics.addon" and "GraphicsMod.ini" sit inside
   "Far Cry 3\bin\").
3. Launch Far Cry 3, open ReShade (K), go to the "Add-ons" tab,
   and expand "FC3 Weather Mod: Graphics & Performance".

How to Uninstall:
- Delete "bin\FC3_WM_2_Graphics.addon" (and "bin\GraphicsMod.ini" /
  "bin\GraphicsPresets.ini") from "Far Cry 3\bin\". Everything returns
  cleanly to your game defaults.


====================================================================
[PORTUGUES (PT-BR)]

O que este add-on faz:
- Adiciona um painel ao vivo de Graficos e Performance dentro da aba
  "Add-ons" do ReShade (em "FC3 Weather Mod: Graphics &
  Performance") para ajustar Afinidade de CPU, D3D11 Multithreaded
  Rendering, Anti-Aliasing, Post-FX, LOD, Distancia de Renderizacao,
  Sombras e Oclusao Ambiente em tempo real, sem precisar editar XML
  nem reiniciar o jogo.
- Funciona nas 3 edicoes do mod (Weather Only, Vanilla Plus, Overhaul)
  e ate no Far Cry 3 100% Vanilla (DX11 v1.06).

Principais Recursos:
Dica: use Ctrl+Clique em qualquer slider para digitar um valor exato.

1. CPU Affinity, Stability & Startup (CPU, Estabilidade e Inicio):
   - Leitura ao vivo da topologia da CPU (incluindo deteccao de
     P-Cores em processadores Intel hibridos), mascara ativa e status
     do patch 4GB LAA.
   - Modos nativos de afinidade de CPU aplicados ao abrir o jogo e ao
     vivo:
     * Default (All Threads): opcao padrao.
     * 4 Physical Cores (Recommended): fixa o Far Cry 3 nos primeiros
       4 nucleos fisicos (0-3) para o frame pacing mais consistente na
       engine Dunia (prioriza P-Cores em CPUs Intel hibridas).
     * 4 Nucleos Fisicos (Skip Core 0), Physical Cores Only, Physical
       Cores (Skip Core 0), 6 Nucleos Fisicos (Skip Core 0), Even/Odd
       Threads ou Custom Thread Mask.
   - Seletor de Prioridade do Processo (Normal / Above Normal / High).
   - Toggle ao vivo de D3D11 Multithreaded Rendering (ativa ou
     desativa a renderizacao multithread D3D11 na hora sem precisar
     reiniciar, preservando o valor do GamerProfile.xml ate voce
     alterar).
   - Skip Intro Videos (-skipintro): toggle nativo que pula os videos
     iniciais da Ubisoft / AMD / Havok e abre direto no Menu Principal
     automaticamente ao iniciar o jogo quando salvo.
   - Monitor de Memoria da Engine (RAM / VAS 32-bit / VRAM): mede em
     tempo real o teto real de memoria virtual 32-bit do Far Cry 3
     (2048 MB sem LAA vs 4096 MB com 4GB LAA), RAM fisica, Private
     Commit, maior bloco contiguo livre (aviso de fragmentacao), uso
     de VRAM DX11 e picos da sessao (com botao Reset Peaks e um mini
     HUD opcional na tela via OSD do ReShade para testar valores altos
     de LOD e Sombras jogando).

2. Anti-Aliasing & Post-FX:
   - FXAA nativo (Off / Standard / High) funcionando mesmo com PostFX
     no Baixo (pode ser combinado com MSAA).
   - Controle ao vivo de Alpha-to-Coverage (MSAA) para bordas de
     folhagem (Default / Off / Standard / Enhanced).
   - Toggles independentes para Gameplay DOF, Cinematic DOF, Motion
     Blur e Reflexos na Agua.

3. LOD & Draw Distance (LOD e Distancia de Renderizacao):
   - Botoes rapidos Vanilla LOD e Mod Default LOD (distancia de
     renderizacao estendida).
   - Sliders ao vivo para Objetos, Distancia de Culling, Arvores,
     Vegetacao, Terreno e Distancia de Texturas de Terreno (100 a
     1500 m).
   - Opcoes para desativar o efeito de Dithering (pontilhado) em
     objetos e vegetacao.

4. Shadows & Quality (Sombras):
   - Presets rapidos: Balanced (3072), Ultra Sharp (4096) e Vanilla
     Ultra (2048).
   - Resolucao de Sombras (1024 a 4096), Soft Shadows (PCF), PCSS,
     SDSM e High-End Shadow Blur.
   - Controles anti-flicker de folhagem distante, distancias das
     cascatas (CSM0/1/2) e bias avancado.

5. Ambient Occlusion (SSAO / HBAO / HDAO):
   - Presets rapidos: Off, HBAO Clean (sombras de contato mais limpas,
     reduzindo muito os halos pretos do vanilla), HBAO Subtle, HDAO
     Clean e Vanilla HBAO.
   - Troca ao vivo do metodo de AO (modos 0 a 6), distancia maxima (20
     a 200 m) e sliders ao vivo de Radius, Strength, Max Pixel Radius
     e Angle Bias.

6. Perfis e Auto-Save:
   - Salve e carregue perfis completos em "bin\GraphicsPresets.ini". A
     configuracao ativa salva automaticamente em "bin\GraphicsMod.ini".

Como Instalar:
1. Precisa do ReShade 5.9+ ou 6.x (32-bit DX11, versao com suporte a
   add-ons) instalado na pasta "bin\" do Far Cry 3.
2. Copie a pasta "bin" daqui para a pasta raiz do Far Cry 3
   (deixando "FC3_WM_2_Graphics.addon" e "GraphicsMod.ini" dentro de
   "Far Cry 3\bin\").
3. Abra o Far Cry 3, abra o ReShade (K), va na aba "Add-ons" e
   abra o painel "FC3 Weather Mod: Graphics & Performance".

Como Desinstalar:
- Apague "bin\FC3_WM_2_Graphics.addon" (e "bin\GraphicsMod.ini" /
  "bin\GraphicsPresets.ini") da pasta "Far Cry 3\bin\". Tudo volta
  para os padroes do jogo.
====================================================================
