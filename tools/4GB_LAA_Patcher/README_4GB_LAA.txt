====================================================================
  FAR CRY 3 - 4GB LAA PATCHER + AUTO-BACKUP (OPTIONAL / RECOMMENDED)
====================================================================

[ENGLISH]

What this tool does:
- Enables the 4GB Large Address Aware (LAA) flag inside Far Cry 3's
  32-bit executables (farcry3_d3d11.exe and farcry3.exe) so the game
  can use up to 4 GB of virtual memory on 64-bit Windows instead of
  being capped at 2 GB.
- Strongly recommended to prevent Out-of-Memory crashes on long
  sessions, extended LOD/draw distance, high shadow resolutions, and
  ReShade + Add-ons.
- Pure Windows batch + PowerShell script (zero third-party EXEs,
  human-readable plain text).

Safety & Backup Guarantees:
- Automatically detects your Far Cry 3 "bin" folder (works with Steam
  on any drive via libraryfolders.vdf, Ubisoft Connect, or manual
  drag-and-drop).
- Refuses to modify files while Far Cry 3 is running.
- Creates a SHA-256 verified backup ("farcry3_d3d11.exe.bak" and
  "farcry3.exe.bak") before modifying any byte, and never overwrites
  an existing backup.
- Recalculates the PE32 OptionalHeader CheckSum after enabling LAA.
- Includes a 1-click Restore Backup option inside the same menu.
- You can confirm 4GB LAA is active in-game inside ReShade under
  "FC3 Weather Mod: Graphics & Performance" (CPU & Stability bar).

How to Use:
1. Double-click "FC3_4GB_LAA_Patcher.bat" from anywhere (you do not
   even need to copy it into the game folder).
2. Confirm the detected "Far Cry 3\bin" folder (or press [3] to paste
   or drag-and-drop your game folder).
3. Press [1] to create a backup and enable 4GB LAA. If your game is
   inside "Program Files (x86)", accept the Administrator prompt when
   asked.
4. To undo at any time, run the same script and press [2] to restore
   your original ".bak" executable.


====================================================================
[PORTUGUES (PT-BR)]

O que esta ferramenta faz:
- Ativa a flag 4GB Large Address Aware (LAA) nos executaveis 32-bit do
  Far Cry 3 (farcry3_d3d11.exe e farcry3.exe), permitindo que o jogo
  use ate 4 GB de memoria virtual no Windows 64-bit em vez do limite
  original de 2 GB.
- Muito recomendado para evitar crashes por falta de memoria em
  sessoes longas, com LOD/distancia de renderizacao estendidos,
  sombras em alta resolucao e ReShade + Add-ons.
- Script 100% nativo do Windows em Batch + PowerShell (nenhum .exe
  externo de terceiros, texto aberto e legivel).

Seguranca e Backup:
- Detecta automaticamente a pasta "bin" do Far Cry 3 (funciona com
  Steam em qualquer HD/SSD via libraryfolders.vdf, Ubisoft Connect ou
  arrastando a pasta manualmente).
- Impede a aplicacao caso o Far Cry 3 esteja aberto.
- Cria um backup verificado por SHA-256 ("farcry3_d3d11.exe.bak" e
  "farcry3.exe.bak") antes de alterar qualquer byte, e nunca
  sobrescreve um backup que ja exista.
- Recalcula o CheckSum PE32 corretamente apos ativar o LAA.
- Inclui opcao de Restaurar Backup em 1 clique no proprio menu.
- Voce pode confirmar que o 4GB LAA esta ativo dentro do jogo pelo
  ReShade em "FC3 Weather Mod: Graphics & Performance".

Como Usar:
1. De dois cliques em "FC3_4GB_LAA_Patcher.bat" de qualquer pasta
   (nem precisa copiar para a pasta do jogo).
2. Confira se a pasta "Far Cry 3\bin" foi detectada corretamente (ou
   aperte [3] para colar ou arrastar a pasta do jogo).
3. Aperte [1] para criar o backup e aplicar o patch 4GB LAA. Se o
   jogo estiver em "Arquivos de Programas (x86)", aceite o pedido de
   Administrador quando aparecer.
4. Para desfazer a qualquer momento, abra o mesmo arquivo e aperte
   [2] para restaurar o executavel original a partir do ".bak".
====================================================================
