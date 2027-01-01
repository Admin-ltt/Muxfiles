# MuxFiles 0.1
Gerenciador de arquivos SDL2 para muOS 2612 (RG34XXSP). **Ainda não testado no aparelho.**

## Gerar o .muxapp
Envie esta pasta (incluindo .github) a um repositório no GitHub. Em Actions, baixe o artifact "MuxFiles". Uma tag (ex.: v0.1) também cria uma Release.
O zip do artifact contém o MuxFiles.muxapp: extraia antes de copiar.

## Instalar
Copie para a pasta ARCHIVE do SD1, abra Applications > Archive Manager, instale e abra Applications > MuxFiles.

## Controles
Direcional navega (lados = página), A abre pasta/arquivo/confirma, B volta, X ações/apaga, Y marca/salva no editor, L1/R1 painel, Start locais/confirmar, Select ocultos, Menu sai.

## Arquivos
- TXT e formatos de texto são abertos no editor integrado.
- PNG, JPG, BMP, GIF e WebP são exibidos no visualizador integrado.
- Outros tipos são enviados ao abridor padrão disponível no sistema.
- O menu X inclui busca recursiva, propriedades, renomear, copiar, mover, excluir e favoritos.

## Dependências
SDL2, SDL2_ttf, SDL2_image e glibc do sistema; fonte DejaVu vai no pacote.

## Atualizar
Instale o novo pacote por cima e mantenha MuxFiles/data/ (favoritos e log). Faça uma cópia dessa pasta antes, por segurança.

## Ainda falta
Remapeamento completo de controles, ícone final e repetição configurável ao segurar o direcional.
Excluir não pode ser cancelado no meio de um item.
