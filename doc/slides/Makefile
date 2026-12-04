# Сборка презентации о Moka: moka-slides.pdf в этом каталоге.
#
# Все пути в .tex-файлах относительны каталога slides. Промежуточные файлы
# и картинки, которые получаются при сборке, лежат в build/ (git его не
# хранит): фотографии из WebP — в JPEG (XeLaTeX не читает WebP), текстовые
# рисунки content/images/*.txt — в PNG шрифтом платы, как на мониторе,
# вырезки из схемы платы — в PDF.
# Рисунок кофеварки content/images/moka-pot.txt повторяет заставку из
# src/app/moka_app.cpp: при её правке его меняют вместе с ней.

DECK  := moka-slides
BUILD := build
FONT  := ../../misc/fonts/Uni2-Terminus18x10.psf.gz

# Сценарии на Python запускает системный интерпретатор: Pillow ставят
# deps-ubuntu и deps-arch пакетом системы, а python3 из PATH может оказаться
# интерпретатором виртуального окружения без Pillow — например, ESP-IDF
# после export.sh. Другой интерпретатор: make PYTHON=...
PYTHON ?= /usr/bin/python3

PHOTOS  := $(patsubst content/images/%.webp,$(BUILD)/images/%.jpg,$(wildcard content/images/*.webp))
SCREENS := $(patsubst content/images/%.txt,$(BUILD)/images/%.png,$(wildcard content/images/*.txt))

# Вырезки из схемы платы LilyGO — векторные PDF. Координаты рамки — в
# пунктах страницы в том виде, в каком её показывает pdftoppm; страницы
# схемы повёрнуты, поэтому ширина и высота бумаги переставлены. Вырезки
# зависят и от Makefile: новая рамка вырезает их заново.
SCHEMATIC := content/images/lilygo_ttgo_vga32_v1.4_schematic.pdf
CROPS     := $(BUILD)/images/vga32-dac.pdf $(BUILD)/images/vga32-connector.pdf \
             $(BUILD)/images/ps2-keyboard.pdf $(BUILD)/images/ps2-level-shifter.pdf \
             $(BUILD)/images/sound-filter.pdf $(BUILD)/images/sound-jack.pdf \
             $(BUILD)/images/sound-amplifier.pdf $(BUILD)/images/board-power.pdf \
             $(BUILD)/images/board-uart.pdf

.PHONY: all images clean deps-ubuntu deps-arch FORCE

# latexmk сам прогоняет xelatex столько раз, сколько нужно (оглавление,
# картинка титульного слайда), и ничего не делает, если PDF свежий.
all: images $(BUILD)/last-modified.tex
	latexmk -xelatex -outdir=$(BUILD) $(DECK)
	cp -f $(BUILD)/$(DECK).pdf $(DECK).pdf

images: $(PHOTOS) $(SCREENS) $(CROPS)

# Резисторы ЦАП и перемычки синхроимпульсов (лист 1).
$(BUILD)/images/vga32-dac.pdf: $(SCHEMATIC) Makefile
	@mkdir -p $(dir $@)
	pdftocairo -q -pdf -f 1 -l 1 -r 72 -x 383 -y 413 -W 170 -H 93 \
	    -paperw 93 -paperh 170 -nocenter -noshrink $< $@

# Разъём VGA (лист 2).
$(BUILD)/images/vga32-connector.pdf: $(SCHEMATIC) Makefile
	@mkdir -p $(dir $@)
	pdftocairo -q -pdf -f 2 -l 2 -r 72 -x 216 -y 297 -W 200 -H 136 \
	    -paperw 136 -paperh 200 -nocenter -noshrink $< $@

# Разъём клавиатуры PS/2 (лист 2).
$(BUILD)/images/ps2-keyboard.pdf: $(SCHEMATIC) Makefile
	@mkdir -p $(dir $@)
	pdftocairo -q -pdf -f 2 -l 2 -r 72 -x 37 -y 26 -W 176 -H 118 \
	    -paperw 118 -paperh 176 -nocenter -noshrink $< $@

# Преобразователь уровней линии CLK мыши (лист 2).
$(BUILD)/images/ps2-level-shifter.pdf: $(SCHEMATIC) Makefile
	@mkdir -p $(dir $@)
	pdftocairo -q -pdf -f 2 -l 2 -r 72 -x 217 -y 27 -W 222 -H 130 \
	    -paperw 130 -paperh 222 -nocenter -noshrink $< $@

# Фильтр и делитель после ЦАП (лист 3).
$(BUILD)/images/sound-filter.pdf: $(SCHEMATIC) Makefile
	@mkdir -p $(dir $@)
	pdftocairo -q -pdf -f 3 -l 3 -r 72 -x 105 -y 75 -W 280 -H 125 \
	    -paperw 125 -paperh 280 -nocenter -noshrink $< $@

# Гнездо 3,5 мм с переключателем (лист 3).
$(BUILD)/images/sound-jack.pdf: $(SCHEMATIC) Makefile
	@mkdir -p $(dir $@)
	pdftocairo -q -pdf -f 3 -l 3 -r 72 -x 448 -y 36 -W 172 -H 128 \
	    -paperw 128 -paperh 172 -nocenter -noshrink $< $@

# Усилитель динамика (лист 3).
$(BUILD)/images/sound-amplifier.pdf: $(SCHEMATIC) Makefile
	@mkdir -p $(dir $@)
	pdftocairo -q -pdf -f 3 -l 3 -r 72 -x 375 -y 180 -W 318 -H 272 \
	    -paperw 272 -paperh 318 -nocenter -noshrink $< $@

# Питание от USB и аккумулятора, зарядка (лист 1).
$(BUILD)/images/board-power.pdf: $(SCHEMATIC) Makefile
	@mkdir -p $(dir $@)
	pdftocairo -q -pdf -f 1 -l 1 -r 72 -x 22 -y 236 -W 490 -H 153 \
	    -paperw 153 -paperh 490 -nocenter -noshrink $< $@

# Мост USB — UART и автоматический вход в загрузчик (лист 1).
$(BUILD)/images/board-uart.pdf: $(SCHEMATIC) Makefile
	@mkdir -p $(dir $@)
	pdftocairo -q -pdf -f 1 -l 1 -r 72 -x 201 -y 17 -W 308 -H 218 \
	    -paperw 218 -paperh 308 -nocenter -noshrink $< $@

$(BUILD)/images/%.jpg: content/images/%.webp
	@mkdir -p $(dir $@)
	convert $< -resize '2000x2000>' -quality 90 $@

$(BUILD)/images/%.png: content/images/%.txt tools/psf2png.py $(FONT)
	@mkdir -p $(dir $@)
	$(PYTHON) tools/psf2png.py $(FONT) $< $@

# Дата на титульном слайде: последняя правка каталога slides в git, а без
# неё — сегодняшняя. Файл переписывается, только когда дата изменилась.
$(BUILD)/last-modified.tex: FORCE
	@mkdir -p $(BUILD)
	@(env TZ=Europe/Moscow git log -1 --format='%cd' --date='format-local:%d.%m.%Y' -- . 2>/dev/null | grep . || date +%d.%m.%Y) > $@.tmp
	@if cmp -s $@.tmp $@; then rm -f $@.tmp; else mv -f $@.tmp $@; fi

clean:
	rm -rf $(BUILD) $(DECK).pdf

deps-ubuntu:
	sudo apt install --no-install-recommends \
	    texlive-latex-base \
	    texlive-latex-recommended \
	    texlive-latex-extra \
	    texlive-fonts-recommended \
	    texlive-xetex \
	    texlive-lang-cyrillic \
	    latexmk \
	    python3-pygments \
	    python3-pil \
	    imagemagick \
	    poppler-utils \
	    fonts-ibm-plex

# То же для Arch Linux. TeX Live там разбит по коллекциям: TikZ и circuitikz —
# в texlive-pictures, latexmk — в texlive-binextra; pdftocairo и pdftoppm —
# в poppler. Чтение WebP и запись JPEG у ImageMagick — необязательные
# зависимости, поэтому libwebp и libjpeg-turbo названы явно.
deps-arch:
	sudo pacman -S --needed \
	    texlive-basic \
	    texlive-latex \
	    texlive-latexrecommended \
	    texlive-latexextra \
	    texlive-fontsrecommended \
	    texlive-pictures \
	    texlive-xetex \
	    texlive-langcyrillic \
	    texlive-binextra \
	    python-pygments \
	    python-pillow \
	    imagemagick \
	    libwebp \
	    libjpeg-turbo \
	    poppler \
	    ttf-ibm-plex
