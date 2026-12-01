# Сборка презентации о Moka: moka-slides.pdf в этом каталоге.
#
# Все пути в .tex-файлах относительны каталога slides. Промежуточные файлы
# и картинки, которые получаются при сборке, лежат в build/ (git его не
# хранит): фотографии из WebP — в JPEG (XeLaTeX не читает WebP), текстовые
# рисунки content/images/*.txt — в PNG шрифтом платы, как на мониторе.
# Рисунок кофеварки content/images/moka-pot.txt повторяет заставку из
# src/app/moka_app.cpp: при её правке его меняют вместе с ней.

DECK  := moka-slides
BUILD := build
FONT  := ../misc/fonts/Uni2-Terminus18x10.psf.gz

PHOTOS  := $(patsubst content/images/%.webp,$(BUILD)/images/%.jpg,$(wildcard content/images/*.webp))
SCREENS := $(patsubst content/images/%.txt,$(BUILD)/images/%.png,$(wildcard content/images/*.txt))

.PHONY: all images clean deps-ubuntu FORCE

# latexmk сам прогоняет xelatex столько раз, сколько нужно (оглавление,
# картинка титульного слайда), и ничего не делает, если PDF свежий.
all: images $(BUILD)/last-modified.tex
	latexmk -xelatex -outdir=$(BUILD) $(DECK)
	cp -f $(BUILD)/$(DECK).pdf $(DECK).pdf

images: $(PHOTOS) $(SCREENS)

$(BUILD)/images/%.jpg: content/images/%.webp
	@mkdir -p $(dir $@)
	convert $< -resize '2000x2000>' -quality 90 $@

$(BUILD)/images/%.png: content/images/%.txt tools/psf2png.py $(FONT)
	@mkdir -p $(dir $@)
	python3 tools/psf2png.py $(FONT) $< $@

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
	    fonts-ibm-plex
