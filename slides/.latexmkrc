# Конфигурация latexmk для презентации.

# XeLaTeX с shell-escape (нужен minted) и без остановки на ошибках ввода.
$xelatex = 'xelatex -shell-escape -interaction=nonstopmode -file-line-error %O %S';
