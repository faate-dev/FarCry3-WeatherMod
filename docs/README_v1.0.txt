[ENGLISH]

--------------------------------------------------------------------
   FAR CRY 3 - WEATHER MOD v1.0 (DX11 v1.06) - THANKS FOR DOWNLOADING
--------------------------------------------------------------------

Requirements:
- Far Cry 3 DX11 v1.06 (Steam / Ubisoft Connect - farcry3_d3d11.exe).
- Does NOT work on DX9 (farcry3.exe) or older versions (e.g. v1.05).

Why does this mod exist?

Weather Mod started after I put hours and hours into Far Cry 3 and
realized I had never seen it rain. Then one day it randomly started
raining, and surprisingly, the rain wasn't bad at all and actually
had some cool effects. The problem was that besides being super
rare, it barely lasted any time at all. That's when I got the idea
to fix the weather with a mod. The deeper I dug into the engine and
the game's code, though, the more broken or unfinished features,
weird design choices, and rough edges I kept finding. Because of
that, it stopped being just a rain fix and turned into a mod trying
to fix pretty much everything Ubisoft left broken, incomplete,
unused, or just plain weird.

--------------------------------------------------------------------

What makes Weather Mod different from other mods out there?

Weather Mod brings new fixes to the game while improving on the ones
that already exist, and it's built to be as modular and customizable
as possible.

Example of the fixes and improvements: there are already mods on
NexusMods that hide the HUD, but they usually come with two annoying
issues:
1. Far Cry 3's HUD is tied to the menus too. So if you disable the
   HUD, the pause menu, shop, map, weapon wheel, etc. all turn
   invisible. The obvious workaround is turning the HUD back on
   every time you open a menu, which gets tedious fast and runs
   straight into the second problem:
2. Those mods usually hardcode a fixed key combo chosen by the mod
   author with no way to change it. For example, ALT+Z. That might
   be great for the author, but not for everyone, since it can clash
   with your GPU overlay or some other app you run.

That's where Weather Mod comes in. Besides hiding the HUD, it keeps
the pause menu, map, shop, crafting, and weapon wheel working
normally even while the gameplay HUD is off. So you can still
navigate menus, buy gear, swap weapons, check the map, and so on. It
also lets you bind any key or combo on your keyboard (and even on a
controller, using either a quick tap or hold) to toggle the HUD and
other visual effects. That's just one example, there are plenty of
similar fixes throughout the mod.

--------------------------------------------------------------------
   HOW IT WORKS
--------------------------------------------------------------------

Here's how it works: if you only install the core mod files
(FC3_d3d11.dll, patch.dat, and patch.fat), you get the mod's default
settings (you can still tweak weather and time manually via
WeatherMod.ini, see the tips at the bottom). If you just want to
drag, drop, and play, it works great out of the box. Where Weather
Mod really shines, though, is with its ReShade Add-ons support,
which lets you customize pretty much everything in-game however you
like.

--------------------------------------------------------------------
   HOW TO INSTALL WEATHER MOD
--------------------------------------------------------------------

1. Open your game folder (on Steam: right-click the game -> Manage
   -> Browse local files).
2. Back up your original "data_win32\patch.dat", "patch.fat", and
   "bin\FC3_d3d11.dll" files.
3. Open "1 - Weather Mod", pick ONE of the 3 editions below, and
   copy all of its contents into your Far Cry 3 root folder
   (overwrite if asked).


EDITION 1: 1 - Weather Mod Vanilla Plus (QoL, Sights, LOD)

Stays as close to vanilla as possible, focusing on quality-of-life
upgrades and bug fixes. Includes all weather and day/night fixes
from Weather Mod Only (Edition 3). Does NOT touch game balance.

What changes:

Weather & Day/Night Cycle:
- Varied dynamic weather: in the original game, rain can only happen
  after 33 straight minutes without dying or loading a checkpoint
  (on top of a bug above 30 FPS that breaks the timer). By default,
  the mod lets rain happen at any time, averaging once every ~2
  in-game days (~144 min / 1-287 min of clear sky), and the timer no
  longer resets on death or reload (in vanilla it does, which is why
  it almost never rains).
  In vanilla, rain was always a heavy thunderstorm. Using the rain
  intensity % function, the mod now randomly rolls between Normal
  Rain / Heavy Rain / Thunderstorm, with reduced rain fog so you can
  actually see. It also adds a 10% chance for it to already be
  raining when you load your save (something that doesn't exist in
  vanilla, makes a lot of sense, and makes the world feel way more
  organic and alive). On top of that, it fixes a vanilla bug where
  turning on the car radio muted rain, wind, and ambient sounds.
- Day/Night cycle: vanilla used 24 minutes for daytime and 6 minutes
  for nighttime, making nights fly by way too fast. The mod changes
  this to 36/36 (72 min for a full day) for a more realistic pace.
  It also fixes two weird Ubisoft choices: in vanilla, dying or
  reloading resets the time of day, and standing still (literally
  not walking) freezes the game clock. That means if it's night and
  you stand still, it stays night forever since time only moves
  while you walk. Both are removed here for better immersion.

Visuals, Camera & Sights:
- Optimized render distance (LOD): heavily reduces vegetation, tree,
  and object pop-in while keeping solid FPS.
- 90 weapon FOV: weapons sit further back in first person and while
  driving, giving you a cleaner view.
- Clean minimalist sights: replaces the huge vanilla dots with clean
  and accurate ones, and removes lens dirt.
- No DLC tattoo on the right arm: removes the extra DLC tattoo from
  Jason's right arm, keeping the classic Tatau on the left clean.

Shop & UI:
- Honest shop stat bars: in vanilla, the store bars flat-out lie
  (for example, the PKM shows 4 damage even though it deals 100, and
  the Vector shows 2 even though it hits harder per shot than the
  MP5). All 32 firearms were recalibrated to display their real
  vanilla damage, fire rate, range, accuracy, and handling without
  changing any prices or actual stats.

Quality of Life & Controls:
- Faster enemy looting animation.
- Offline DLC unlock.
- Improved mouse/keyboard controls: mouse sensitivity cap removed
  and instant tap "E" interaction (no more holding the key down).

These are just the default changes without ReShade. This edition
really shines because it supports all ReShade add-ons, letting you
customize every part of the mod.

Everything related to balance (weapon stats, enemies, wildlife,
prices, crafting, skills, pouches, encounters) stays 100% original.


EDITION 2: 2 - Weather Mod Director's Cut (Overhaul)
(Folder: "2 - Weather Mod Overhaul (Rebalanced)")

For those who have already played Far Cry 3 multiple times and want
something different: Edition 2 is kind of a mix between a harder New
Game Plus and my personal tastes, built around a "play your way"
style by rebalancing several parts of the original game. (This
edition is completely experimental and still in testing/balancing,
so some weapons or mechanics might feel too strong while others feel
too weak. There's still plenty to tweak over time, and since this
isn't the main focus of the mod, treat it as a bonus.)

Includes EVERYTHING from Edition 1 (Vanilla Plus), plus:

Combat, Enemies & Wildlife:
- Fair enemy health/armor scaling curve.
- More dangerous wildlife.

Gunplay, Realistic Range & Hipfire Overhaul (All 32 Weapons):
- Realistic range and smooth damage drop-off across all classes
  (bullets no longer stop doing damage past 60-80m).
- Rebalanced damage and recoil on all 32 firearms so EVERY class
  stays viable from start to finish.
- Realistic vertical recoil with no random side-to-side shake, clean
  and accurate ADS, and drastically reduced weapon sway.
- All 6 SMGs buffed.
- Full hipfire overhaul (buffed).

Attachments, 3D Fixes & Handling:
- 3 attachment slots unlocked on compatible base weapons.
- Working suppressors unlocked in the shop for the Desert Eagle
  (D50), the 3 base shotguns, AK-47, P416, STG-90, ACE, 1911, and
  SVD, plus the suppressed Bull Signature (with a super tight
  slug-style choke for lethal mid-range accuracy), all with 3D
  alignment fixes and updated shop preview framing.
- AMR .50 (Signature): realistic anti-materiel impact (destroys
  vehicles and Heavies in 1 direct shot), balanced with a 3-round
  magazine.
- Manual reload enabled (weapons won't auto-reload when empty).
- Pistol triggers fixed on controllers (fast semi-auto fire without
  having to pull the trigger all the way down).
- Edition 2 shop stat bars recalibrated to match all v1.0 values.

Hunting, Crafting, Skills, Economy & World:
- Harder gear crafting recipes requiring more animal variety and
  green leaves. Examples:
  - Simple Ammo Pouch: 2x Boar, 2x Pig, 2x Green Leaf.
  - Rugged Ammo Pouch: 2x Buffalo, 2x Cassowary, 3x Tapir,
    4x Green Leaf.
  - 3-Weapon Holster: 2x Tapir, 2x Boar, 2x Buffalo, 4x Green Leaf.
  - XL Ammo Pouch: 1x Golden Tiger, 3x Black Bear, 5x Leopard,
    6x Green Leaf.
- Skill tree unlocks earlier in the story and Radio Towers give
  1000 XP.
- "Play your way" early weapon unlocks: removes the South Island
  story lock on the ACE, P416, D50, MKG, SPAS-12, BZ19, Vector .45
  ACP, and Z93 (plus the tower lock on the Cannon), so you can grab
  them much earlier in the campaign.
- Expanded pouches (SMG reserve ammo scales up smoothly: Base 40 ->
  Simple 120 -> Rugged 240 -> Heavy 400 -> XL 600), larger extended
  magazines (1911, D50, F1, MS16, SVD, Skorpion, and MP5), and XL
  Wallet expanded up to $25,000 ($500 -> $1,000 -> $2,500 -> $4,500
  -> $25,000).
- Balanced economy: no extra purchasable syringes (keeps original
  crafting useful), fair ammo/explosives/armor prices (Pistol $10,
  SMG $20, Shotgun $25, AR $35, Sniper $45, LMG $60, Body Armor
  $200/$300/$400), unlocked attachments, and higher skin values.
- More patrols and open-world encounters.


EDITION 3: 3 - Weather Mod Only (Weather & Day/Night Only)

Best if you want the 100% original game with only the dynamic
weather and day/night cycle fixes, or if you want to combine it with
other mods, port it, or build your own modpack.

What changes:
- Includes the exact same Varied Dynamic Weather, 10% Rain on Load,
  Car Radio audio fix, and 36/36 Day/Night Cycle fixes described in
  Edition 1 above.
- Everything else (weapons, graphics, sights, UI, economy, crafting,
  enemies, wildlife, and difficulty) stays 100% original.

--------------------------------------------------------------------
   HOW TO INSTALL THE ADD-ONS
--------------------------------------------------------------------

1. Open the mod folder, go to "2 - ReShade and Addons", and copy the
   "bin" folder from "1 - Reshade" into your game's root folder.
2. Open "2 - Addons" and copy the "bin" folder from whichever
   add-ons you want into your game's root folder. If you want all 7
   at once, just copy the "bin" folder from "0 - ALL IN ONE (All 7
   Add-ons)". Press K in-game -> "Add-ons" tab.

Remember: you only need to install the add-ons you're actually going
to use. If you're not sure, feel free to install all of them and
explore each one. Add-ons 2 through 7 work on all 3 editions and
even on 100% Vanilla Far Cry 3 (DX11 v1.06). Only Add-on 1 requires
the patched "FC3_d3d11.dll" from one of the Weather Mod editions.

Here are the add-ons:

1 - Weather & Time Control (ReShade Add-on): lets you fine-tune rain
and day/night cycle values, with built-in presets ready to go. You
can also revert specific fixes if you want, like bringing back time
resets on death/reload, freezing time when standing still like
vanilla, disabling rain-on-load chance, turning off varied rain,
etc. Comes with several presets (more frequent rain, longer days,
sync with PC clock) and a debug tab to force weather, time of day,
and live sky cloud dome controls (texture swap, blend, drift speed,
and cloud visibility toggle).

2 - Graphics & Performance (ReShade Add-on): puts performance tools
first, letting you check if 4GB LAA is active, monitor live 32-bit
engine memory usage (VAS ceiling, RAM, fragmentation, DX11 VRAM, and
an optional on-screen HUD for testing high LOD/Shadows), skip Ubisoft
startup intros, and set CPU affinity such as 4 physical cores (this
usually works better with the game engine for FPS and stability, so
it's worth testing different setups if you have low FPS or stutters).
It also gives you graphics toggles like FXAA (which is tied to the
Post FX setting in vanilla, but completely standalone in this mod),
Alpha-to-Coverage, Motion Blur, DOF, LOD, render distance, shadows,
and Ambient Occlusion (HBAO Clean / Subtle / HDAO).

3 - Weapon & Camera FOV Control (ReShade Add-on): lets you tweak
weapon FOV (hipfire and ADS), world camera FOV (up to 130 degrees),
and camera/weapon sway, shake, and visual firing recoil (for true
zero gun recoil, use the Debug Trainer's No Recoil toggle).

4 - Mouse Sensitivity & Raw Input (ReShade Add-on): separates mouse
sensitivity from controller sensitivity, lets you dial in exact
hipfire and ADS sensitivity (with multipliers and a cm/360
calculator), invert X/Y, and force Raw Input (removes mouse
smoothing and the game's turn speed cap).

5 - Controller & Aim Assist Control (ReShade Add-on): removes the
exclusive lock between Keyboard/Mouse and Controller (with quick
Lock buttons and HUD icon toggles) and lets you tweak Aim Assist,
16-button remapping (with automatic menu bypass), controller
sensitivity, deadzones, response curve, hair-triggers, and rumble.

6 - HUD & Effects Control (ReShade Add-on): focused on immersion and
visual toggles (works on all 3 editions and even 100% Vanilla). It
hides the gameplay HUD natively while keeping Pause, Map, Shop,
Crafting, and the Weapon Wheel (LB / 1-0) working, lets you toggle
Jason's original flashlight anywhere (Alt + F, including a 100%
manual mode), and adds Holster / Empty Hands (H, which puts your
weapon away with the smooth Safe Zone animation, hides the center
dot, and keeps your hands empty until you press it again while
keeping Camera, Wingsuit, and stealth takedowns working). You can
also remove camera wallhack outlines and overhead tag icons, toggle
13 individual visual effects (blinking glow on bodies/items/plants,
bloom, lens flare, bullet tracers, screen blood/water, etc.), and
set custom Keyboard and Controller binds with a Tap/Hold timer
slider for every single item.

7 - Debug Trainer & Testing Tools (ReShade Add-on): works as a safe
testing trainer (temporary cheats always start OFF when launching
the game), with God Mode, Infinite Ammo, Immortal Enemies, Ghost
Mode, No Recoil, instant Money/XP, Shop/Crafting/Skill unlocks, an
option to permanently unlock the Wingsuit on your save, and an
unlock for "Reset Outposts" so you can reset outposts anytime from
the native ESC -> Options -> Gameplay menu.


====================================================================
Extra mod tips and game performance:
- Enable 4GB Large Address Aware (LAA) on "bin\farcry3_d3d11.exe"
  using the official Large Address Aware tool from TechPowerUp
  (recommended to avoid Out-of-Memory crashes with high LOD/shadows).
- Cap your FPS via your GPU driver or RTSS for smoother frametimes.
- Enable "4 Physical Cores (Recommended)" in Add-on
  2 - Graphics & Performance (ReShade Add-on).
- Don't want to use ReShade? You can still tweak Weather and Time by
  copying just "bin\WeatherMod.ini" (from Add-on 1) into your game's
  "bin" folder and editing it in Notepad. The DLL automatically
  reloads your changes every 0.25 seconds.
- Antivirus note: because the add-ons are compiled C++ DLLs (.addon),
  some antivirus tools may flag a false positive.

Credits:
- ReShade 6.8.0 (dxgi.dll, bundled with add-on support) by crosire
  (https://reshade.me).
====================================================================


[PORTUGUES (PT-BR)]

--------------------------------------------------------------------
   FAR CRY 3 - WEATHER MOD v1.0 (DX11 v1.06) - OBRIGADO POR BAIXAR
--------------------------------------------------------------------

Requisitos:
- Far Cry 3 DX11 v1.06 (Steam / Ubisoft Connect - farcry3_d3d11.exe).
- NAO funciona em DX9 (farcry3.exe) nem em versoes antigas (ex:
  v1.05).

Por que esse mod existe?

O Weather Mod foi criado depois de eu jogar Far Cry 3 varias e
varias horas e perceber que eu nunca tinha visto chuva no jogo. Ate
que, uma vez, aleatoriamente comecou a chover e, surpreendentemente,
a chuva do jogo nao era mal feita e ate tinha alguns efeitos
interessantes. Mas, alem de ser super rara, ela durou pouquissimo
tempo, e foi ai que eu tive a ideia de tentar consertar o clima do
jogo criando esse mod. Porem, quanto mais eu me aprofundava na
engine e no codigo do jogo, mais eu descobria mecanicas e features
quebradas ou incompletas, decisoes de design bem estranhas e sem
sentido, falta de polimento e etc. Isso acabou fazendo com que o mod
nao fosse mais so um mod para consertar a chuva, e sim um mod para
tentar consertar basicamente tudo o que a Ubisoft deixou quebrado,
incompleto, nao implementado ou sem sentido.

--------------------------------------------------------------------

Qual a diferenca e a vantagem do Weather Mod em relacao a outros
mods que ja existem?

O Weather Mod tem a vantagem de trazer novas correcoes ao jogo e
melhorar as que ja existem, alem de ser o mais modular e
customizavel possivel.

Exemplo das correcoes e melhorias: no NexusMods ja existem mods que
tiram o HUD do jogo. Porem, esses mods geralmente vem com dois
problemas:
1. O HUD do Far Cry 3 e responsavel tambem pelos menus, ou seja, se
   voce remover o HUD, os menus de pausa, loja, mapa, roda de armas
   e etc. ficam todos invisiveis. A solucao obvia e voce voltar o
   HUD sempre que for abrir um menu, mas isso pode acabar sendo
   chato e e afetado diretamente pelo segundo problema:
2. Geralmente esses mods possuem uma combinacao de teclas fixa para
   remover o HUD, escolhida pelo autor do mod e sem possibilidade de
   alteracao. Exemplo aleatorio: ALT+Z. Essa combinacao de teclas
   pode ser muito boa para o autor do mod, mas nao para todo mundo,
   pois ela pode conflitar com o atalho para abrir o overlay da
   placa de video ou de algum outro aplicativo seu.

E e ai que entra o Weather Mod: alem de obviamente remover o HUD,
ele possui um sistema que mantem o menu de pausa, mapa, loja,
crafting e a roda de armas funcionando normalmente mesmo com o HUD
do jogo removido. Assim, mesmo com o HUD desligado, voce consegue
navegar nos menus, comprar armas, trocar de arma, acessar o mapa e
etc. Ele tambem permite definir qualquer tecla ou atalho no teclado
(e ate no controle, com toque rapido ou segurando o botao) para
alternar o HUD e outros efeitos visuais. Isso foi apenas um exemplo
isolado, dentro do mod ha inumeras correcoes semelhantes a essa.

--------------------------------------------------------------------
   COMO FUNCIONA
--------------------------------------------------------------------

O mod funciona da seguinte maneira: caso voce instale apenas os
arquivos do mod em si (FC3_d3d11.dll, patch.dat e patch.fat), voce
tera os valores padrao do mod (ainda da para ajustar clima e tempo
pelo WeatherMod.ini, veja as dicas no final). Para quem quer apenas
instalar e jogar, funciona perfeitamente. Porem, o Weather Mod
brilha mesmo por ter suporte aos Addons do ReShade, que fazem com
que voce possa customizar praticamente tudo dentro do jogo, do jeito
que quiser.

--------------------------------------------------------------------
   COMO INSTALAR O WEATHER MOD
--------------------------------------------------------------------

1. Abra a pasta do seu jogo (na Steam: clique com o botao direito no
   jogo -> Gerenciar -> Explorar arquivos locais / Browse local
   files).
2. Faca backup dos seus arquivos originais "data_win32\patch.dat",
   "patch.fat" e "bin\FC3_d3d11.dll".
3. Abra "1 - Weather Mod", escolha UMA das 3 edicoes abaixo e copie
   todo o conteudo dela para a pasta raiz do Far Cry 3 (substituindo
   se pedir).


EDICAO 1: 1 - Weather Mod Vanilla Plus (QoL, Sights, LOD)

Tenta ao maximo manter o jogo fiel ao original, mas tem o foco em
melhorar a qualidade de vida e corrigir bugs do jogo. Inclui todas
as correcoes de clima e ciclo dia/noite da Weather Mod Only (Edicao
3). Nao mexe no balanceamento do jogo.

O que muda:

Clima e Ciclo Dia/Noite:
- Clima dinamico variado: no jogo original, a chuva so e possivel de
  acontecer apos 33 minutos seguidos sem morrer ou carregar algum
  checkpoint (alem de um bug acima de 30 FPS que quebra o
  cronometro). No padrao do mod foi alterado para que a chuva possa
  acontecer a qualquer momento, chovendo em media a cada ~2 dias no
  jogo (~144 min / 1-287 min de ceu limpo), e o contador nao e
  reiniciado ao morrer ou ao dar load (no jogo original e, por isso
  quase nao chove).
  No jogo original a chuva sempre era uma tempestade com trovoes.
  Usando a funcao de intensidade de chuva em %, foi feito com que
  aleatoriamente agora seja sorteado entre Chuva Normal / Forte /
  Tempestade com trovoes, juntamente com a neblina de chuva
  reduzida. Tambem foi adicionada uma chance de 10% de ja estar
  chovendo ao carregar o save (coisa que nao existe no jogo
  original, mas faz bastante sentido e deixa o jogo mais organico e
  vivo), alem de corrigir o bug do jogo original onde ligar o radio
  do carro silenciava o som da chuva, do vento e do ambiente.
- Ciclo do dia: no jogo original, o ciclo do dia era de 24 minutos
  para o dia e 6 minutos para a noite, o que deixava as noites muito
  rapidas. No mod, foi alterado para 36/36 (72 min por dia completo)
  para um maior realismo. Alem disso, foram alteradas algumas
  decisoes estranhas da Ubisoft sobre o ciclo do dia: no jogo
  original, ao morrer ou dar reload o horario do dia reseta, e ao
  ficar parado (literalmente parado, sem andar) o horario do jogo
  congela, ou seja, se estiver de noite e voce ficar parado, vai
  ficar de noite para sempre, pois o horario so avanca enquanto voce
  anda. No mod, ambas foram removidas para maior realismo e imersao.

Visual, Camera e Miras:
- Distancia de renderizacao (LOD) otimizada: reduz muito o pop-in de
  vegetacao, arvores e objetos mantendo otimo FPS.
- FOV 90 nas armas: as armas ficam mais afastadas em primeira pessoa
  e ao dirigir, deixando a tela mais limpa.
- Miras minimalistas limpas: substitui os pontos grandes do original
  por pontos limpos e precisos e remove a sujeira das lentes.
- Sem tatuagem DLC no braco direito: remove a tatuagem extra de DLC
  do braco direito do Jason, mantendo limpa a Tatau classica do
  braco esquerdo.

Loja e Interface:
- Barrinhas de status honestas na loja: no jogo original, as barras
  da loja contradizem os numeros reais (por exemplo, a PKM mostra 4
  de dano mesmo dando 100, e a Vector mostra 2 mesmo dando mais dano
  por tiro que a MP5). Todas as 32 armas de fogo foram recalibradas
  para mostrar o dano, cadencia, alcance, precisao e manuseio reais
  do jogo vanilla, sem alterar nenhum preco ou status.

Qualidade de Vida e Controles:
- Animacao de loot em inimigos mais rapida.
- Desbloqueio offline de DLCs.
- Controles de mouse/teclado melhorados: limite de sensibilidade do
  mouse removido e interacao instantanea no "E" (nao e mais
  necessario segurar a tecla).

Isso e apenas o que muda ao instalar o mod por padrao (sem ReShade).
Essa versao brilha por suportar todos os addons do ReShade, entao
voce tem acesso e pode customizar tudo no mod.

Tudo ligado a balanceamento (status de armas, inimigos, animais,
precos, crafting, skills, bolsas, encontros) continua 100% original.


EDICAO 2: 2 - Weather Mod Director's Cut (Overhaul)
(Pasta: "2 - Weather Mod Overhaul (Rebalanced)")

Para aqueles que ja jogaram Far Cry 3 varias vezes e querem algo
diferente: a Edicao 2 e uma especie de mistura de um New Game Plus
dificultado com gostos pessoais meus, focado em ser um "jogue do seu
jeito" rebalanceando diversas coisas do jogo original. (E totalmente
experimental e esta em balanceamento/teste, entao algumas armas ou
mecanicas podem estar fortes demais e outras fracas demais. Ainda
tem bastante coisa para mexer e melhorar com o tempo, e como esse
nao e o foco principal do mod, leve essa edicao apenas como um
bonus.)

Inclui TUDO da Edicao 1 (Vanilla Plus), mais:

Combate, Inimigos e Fauna:
- Curva justa de vida/armadura dos inimigos.
- Fauna mais perigosa.

Gunplay, Alcance Realista e Revisao de Hipfire (Todas as 32 Armas):
- Alcance realista e queda suave de dano em todas as classes (armas
  nao param mais de dar dano a 60-80m).
- Dano e recuo rebalanceados nas 32 armas de fogo para TODA classe
  ser viavel do comeco ao fim do jogo.
- Recuo vertical realista, sem tremida lateral aleatoria, mira (ADS)
  limpa e precisa, e sway das armas drasticamente reduzido.
- Todas as 6 SMGs buffadas.
- Revisao completa de Hipfire (buffado).

Acessorios, Correcoes 3D e Manuseio:
- 3 slots de acessorios liberados nas armas base compativeis.
- Silenciadores funcionais liberados na loja para a Desert Eagle
  (D50), as 3 shotguns base, AK-47, P416, STG-90, ACE, 1911 e SVD,
  alem da Bull Especial silenciada (com choke super fechado estilo
  slug para precisao letal a media distancia), tudo com correcoes 3D
  de encaixe e enquadramento no preview da loja.
- AMR .50 (Especial): impacto anti-material realista (destroi
  veiculos e Heavies com 1 tiro direto), balanceada com pente de 3
  tiros.
- Recarga manual ativada (armas nao recarregam sozinhas ao zerar).
- Gatilho das pistolas corrigido no controle (disparam rapido sem
  precisar apertar o gatilho ate o fundo).
- Barrinhas da loja da Edicao 2 recalibradas para todos os valores
  da v1.0.

Caca, Crafting, Skills, Economia e Mundo:
- Receitas de equipamentos dificultadas com mais variedade de caca e
  folhas verdes. Exemplos:
  - Bolsa de Municao Simples: 2x Javali, 2x Porco, 2x Folha Verde.
  - Bolsa de Municao Robusta: 2x Bufalo, 2x Casuar, 3x Anta,
    4x Folha Verde.
  - Coldre de 3 Armas: 2x Anta, 2x Javali, 2x Bufalo, 4x Folha
    Verde.
  - Bolsa de Municao XL: 1x Tigre Dourado, 3x Urso Negro,
    5x Leopardo, 6x Folha Verde.
- Arvore de habilidades liberada mais cedo na campanha e Torres de
  Radio dao 1000 XP.
- "Jogue do seu jeito" (armas liberadas mais cedo): remove a trava
  da Ilha Sul das 8 armas ACE, P416, D50, MKG, SPAS-12, BZ19,
  Vector .45 ACP e Z93 (alem da trava da torre da Cannon),
  permitindo usar essas armas bem mais cedo na campanha.
- Bolsas expandidas (municao reserva de SMG sobe gradualmente: Base
  40 -> Simples 120 -> Robusta 240 -> Pesada 400 -> XL 600), pentes
  estendidos maiores (1911, D50, F1, MS16, SVD, Skorpion e MP5) e
  Carteira XL expandida ate $25.000 ($500 -> $1.000 -> $2.500 ->
  $4.500 -> $25.000).
- Economia equilibrada: sem seringas extras compraveis (mantem o
  crafting original), precos justos de municao/explosivos/coletes
  (Pistola $10, SMG $20, Shotgun $25, AR $35, Sniper $45, LMG $60,
  Coletes $200/$300/$400), acessorios liberados e peles valorizadas.
- Mais patrulhas e encontros no mundo aberto.


EDICAO 3: 3 - Weather Mod Only (Apenas Clima e Dia/Noite)

Ideal para quem quer o jogo 100% original apenas com os fixes de
clima dinamico e ciclo de dia/noite, ou para juntar com outros mods,
portar ou montar seu proprio modpack.

O que muda:
- Inclui exatamente os mesmos fixes de Clima Dinamico Variado, 10%
  de Chuva ao Carregar, fix do radio do carro e Ciclo Dia/Noite
  36/36 descritos na Edicao 1 acima.
- Todo o resto (armas, graficos, miras, interface, economia,
  crafting, inimigos, animais e dificuldade) continua 100% original.

--------------------------------------------------------------------
   COMO INSTALAR OS ADDONS
--------------------------------------------------------------------

1. Abra a pasta do mod, va em "2 - ReShade and Addons" e copie a
   pasta "bin" de "1 - Reshade" para a pasta raiz do seu jogo.
2. Abra a pasta "2 - Addons" e copie a pasta "bin" dos addons que
   voce quiser para a pasta raiz do seu jogo. Se quiser instalar
   todos os 7 de uma vez, e so copiar a pasta "bin" de "0 - ALL IN
   ONE (All 7 Add-ons)". Aperte K no jogo -> aba "Add-ons".

Lembre-se: voce so precisa instalar os addons que vai usar. Na
duvida, fique a vontade para instalar todos e explorar cada um. Os
addons 2 a 7 funcionam nas 3 edicoes e ate no Far Cry 3 100%
Vanilla (DX11 v1.06). Apenas o Add-on 1 precisa da "FC3_d3d11.dll"
modificada de uma das edicoes do Weather Mod.

Lista de addons:

1 - Weather & Time Control (ReShade Add-on): da a opcao de
customizar precisamente valores de chuva e de ciclo do dia, com
presets ja disponiveis. Tambem e possivel reverter alguns fixes,
como fazer o tempo resetar novamente ao morrer ou ao dar load, fazer
o horario congelar ao ficar parado igual no jogo original, desligar
a probabilidade de chover ao iniciar o jogo, desligar a chuva
variada, etc. Acompanha varios presets prontos (chuva mais
frequente, dias mais longos, sincronizar com relogio do PC) e uma
aba de debug para forcar climas, horarios e controlar as nuvens do
ceu ao vivo (troca de textura, blend, velocidade e visibilidade).

2 - Graphics & Performance (ReShade Add-on): traz primeiro opcoes de
performance, permitindo checar se voce possui 4GB LAA, acompanhar em
tempo real o uso de memoria da engine 32-bit (teto de VAS, RAM,
fragmentacao, VRAM DX11 e mini HUD opcional na tela para testar
valores altos de LOD/Sombras), pular as intros da Ubisoft ao abrir o
jogo e definir a afinidade da CPU, como 4 nucleos fisicos (geralmente
funciona melhor com a engine do jogo, dando mais FPS e estabilidade,
vale a pena testar diferentes configuracoes caso voce esteja com pouco
FPS ou problemas de desempenho). Tambem traz opcoes graficas como FXAA
(que no jogo e atrelado a configuracao de Post FX, mas no mod e
totalmente individual), Alpha-to-Coverage, Motion Blur, DOF, LOD,
distancia de renderizacao, sombras e oclusao de ambiente (HBAO Clean /
Subtle / HDAO).

3 - Weapon & Camera FOV Control (ReShade Add-on): da a opcao de
customizar o FOV das armas (hipfire e ADS), o FOV da camera do mundo
(ate 130 graus) e o balanco/tremor/recoil visual da camera e dos
tiros (para zerar o recuo fisico da arma, use a opcao No Recoil do
Debug Trainer).

4 - Mouse Sensitivity & Raw Input (ReShade Add-on): separa a
sensibilidade do mouse da do controle, permite ajustar com precisao
hipfire e ADS (com multiplicadores e calculadora cm/360), inverter
mouse X/Y e forcar Raw Input (remove suavizacao e o teto de
velocidade do jogo).

5 - Controller & Aim Assist Control (ReShade Add-on): remove a trava
exclusiva entre Teclado/Mouse e Controle (com botoes rapidos de Lock
e icones de HUD) e permite ajustar Aim Assist, remapeamento dos 16
botoes (com bypass automatico nos menus), sensibilidade do controle,
deadzone, curva de resposta, hair-triggers e vibracao.

6 - HUD & Effects Control (ReShade Add-on): focado em imersao e
controles visuais (funciona nas 3 edicoes e ate no jogo 100%
Vanilla). Esconde o HUD de gameplay nativamente mantendo Pause,
Mapa, Loja, Crafting e Roda de Armas (LB / 1-0) funcionando, deixa
ligar e desligar a lanterna original do Jason em qualquer lugar
(Alt + F, inclusive com modo 100% manual) e adiciona o Coldre / Sem
Armas na Mao (H, guarda a arma com a animacao suave das Safe Zones,
tira o pontinho da mira central e trava as maos vazias ate voce
apertar de novo, mantendo Camera, Wingsuit e takedowns stealth
funcionando). Tambem permite remover o wallhack e os icones da
camera, desligar 13 efeitos visuais individuais (brilho piscante de
corpos/itens/plantas, bloom, lens flare, tracantes, sangue/agua na
tela, etc.) e configurar atalhos separados para Teclado e Controle
com slider de toque rapido ou segurar (Tap/Hold) para cada item.

7 - Debug Trainer & Testing Tools (ReShade Add-on): funciona como um
Trainer seguro para testes (os cheats temporarios comecam desligados
ao abrir o jogo), com God Mode, Municao Infinita, Inimigos Imortais,
Ghost Mode, Sem Recuo, Dinheiro/XP instantaneos, desbloqueio de
Loja/Crafting/Skills, a opcao de liberar o Wingsuit permanentemente
no save e o desbloqueio de "Reset Outposts" para resetar os postos
avancados a qualquer momento pelo menu nativo ESC -> Options ->
Gameplay.


====================================================================
Dicas extras do mod e sobre o desempenho do jogo:
- Ative o 4GB Large Address Aware (LAA) no "bin\farcry3_d3d11.exe"
  usando a ferramenta oficial Large Address Aware da TechPowerUp
  (recomendado para evitar crashes por falta de memoria).
- Trave o FPS pelo driver de video ou pelo RTSS para melhorar o
  frametime do jogo.
- Ative o "4 Physical Cores (Recommended)" no Addon
  2 - Graphics & Performance (ReShade Add-on).
- Nao quer usar ReShade? Voce ainda pode configurar o Clima e o
  Tempo copiando apenas o "bin\WeatherMod.ini" (do Addon 1) para a
  pasta "bin" do jogo e editando no Bloco de Notas. A DLL recarrega
  suas mudancas automaticamente a cada 0,25 segundo.
- Aviso sobre antivirus: como os addons sao DLLs C++ compiladas
  (.addon), alguns antivirus podem gerar falso positivo.

Creditos:
- ReShade 6.8.0 (dxgi.dll, incluido com suporte a add-ons) por
  crosire (https://reshade.me).
====================================================================