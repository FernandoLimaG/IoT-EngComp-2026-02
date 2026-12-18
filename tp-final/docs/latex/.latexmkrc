# Diretórios de compilação
$aux_dir = 'tex_aux';
$out_dir = '.';

# Emulação do diretório auxiliar no TeX Live
$emulate_aux = 1;

# Compilação com PDFLaTeX
$pdf_mode = 1;

$pdflatex = 'pdflatex -shell-escape -synctex=1 -interaction=nonstopmode -file-line-error %O %S';
