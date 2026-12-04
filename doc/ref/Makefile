.PHONY: all doxygen pdf pdf-pandoc docx clean changelog dots puml copy-img \
        deps-ubuntu deps-ubuntu-html deps-ubuntu-pdf \
        deps-arch deps-arch-html deps-arch-pdf last-modified

# Часовой пояс для дат: PST оставлен как в исходном Makefile, чтобы метки
# совпадали с уже сгенерированными артефактами.
# Даты и история изменений берутся из журнала git по каталогу doc без
# презентации doc/slides: её правки — не правки документации. Пути — от
# корня проекта, чтобы в журнал попали и правки из тех времён, когда
# документация лежала прямо в doc, а не в doc/ref.
DOC_PATHS := -- ':(top)doc' ':(top,exclude)doc/slides'
timestamp := $(shell TZ=PST git log -1 --remove-empty --no-merges --format='%cd' --date="format-local:%Y%m%d" $(DOC_PATHS))

# Версия Moka из файла VERSION в корне проекта подставляется в Doxyfile
# как $(MOKA_VERSION).
export MOKA_VERSION := $(shell tr -d '" \n' < ../../VERSION)

# PlantUML: команда из пакета plantuml (есть и в Ubuntu, и в Arch). Можно
# переопределить через `make puml PLANTUML='java -jar /path/to/plantuml.jar'`.
PLANTUML ?= plantuml


all: doxygen


# Зависимости для Ubuntu: всё сразу или по частям — минимум для HTML и
# пакеты для PDF и DOCX. Полный набор ставит около 1 ГБ TeX Live.
deps-ubuntu: deps-ubuntu-html deps-ubuntu-pdf

# Минимум для HTML-документации.
deps-ubuntu-html:
	sudo apt install -y doxygen doxygen-gui graphviz plantuml

# Дополнительные пакеты для сборки PDF / DOCX через XeLaTeX и pandoc.
deps-ubuntu-pdf:
	sudo apt install -y build-essential clang \
	                    pandoc pandoc-plantuml-filter \
	                    texlive-xetex \
	                    texlive-fonts-extra texlive-fonts-recommended \
	                    texlive-lang-cyrillic texlive-latex-extra \
	                    texlive-pstricks texlive-science \
	                    fonts-dejavu fonts-cmu

# То же для Arch Linux.
deps-arch: deps-arch-html deps-arch-pdf

# Минимум для HTML-документации; doxywizard входит в пакет doxygen.
deps-arch-html:
	sudo pacman -S --needed doxygen graphviz plantuml

# Пакеты для PDF и DOCX. texlive-science у Arch называется
# texlive-mathscience, pandoc — pandoc-cli. pandoc-plantuml-filter в
# репозиториях Arch нет: он ставится из PyPI через pipx, в ~/.local/bin,
# который должен быть в PATH (pipx ensurepath). Шрифты CMU лежат в
# texlive-fontsextra, но XeLaTeX ищет шрифты по имени через fontconfig, а
# шрифты TeX Live ему не видны, пока не подключён 09-texlive-fonts.conf из
# texlive-basic.
deps-arch-pdf:
	sudo pacman -S --needed base-devel clang \
	                        pandoc-cli python-pipx \
	                        texlive-xetex \
	                        texlive-fontsextra texlive-fontsrecommended \
	                        texlive-langcyrillic texlive-latexextra \
	                        texlive-pstricks texlive-mathscience \
	                        ttf-dejavu
	pipx list --short | grep -q '^pandoc-plantuml-filter ' || pipx install pandoc-plantuml-filter
	sudo ln -sf /usr/share/fontconfig/conf.avail/09-texlive-fonts.conf /etc/fonts/conf.d/
	fc-cache -f


# Старый вывод удаляется до того, как картинки из dot, puml и md/images
# кладутся в html/images: иначе rm -rf html удалил бы их до запуска Doxygen.
doxygen:
	@rm -rf html
	$(MAKE) dots puml copy-img
	doxygen

pdf-pandoc:	changelog dots puml
	pandoc -F pandoc-plantuml --resource-path=md -f markdown+smart md/*.md -o moka-$(timestamp).pdf

# Doxygen готовит latex/ (графы — в PDF, USE_PDFLATEX = YES), затем XeLaTeX
# собирает refman.pdf.
pdf: changelog last-modified
	@rm -rf html latex
	$(MAKE) dots puml copy-img
	doxygen
	cp tex/moka.sty latex/
	cd latex && $(MAKE) LATEX_CMD=xelatex && mv refman.pdf ../moka-$(timestamp).pdf

docx:	changelog dots puml
	pandoc -F pandoc-plantuml --resource-path=md -f markdown+smart md/*.md -o moka-$(timestamp).docx

last-modified:
	$(shell env TZ=Europe/Moscow git log -1 --remove-empty --no-merges --format='%cd' --date="format:%B %d %Y" $(DOC_PATHS) > last-modified.tex)

dots:
	if [ ! -d html/images ]; then \
		mkdir -p html/images; \
	fi
	for i in `find dot -name '*.dot'`; \
	do \
		j=html/images/`basename $$i`.png; \
		dot -Tpng "$$i" -o$$j; \
	done

puml:
	if [ ! -d html/images ]; then \
		mkdir -p html/images; \
	fi
	for i in `find puml -name '*.puml' 2>/dev/null`; \
	do \
		$(PLANTUML) -tpng "$$i" -o../html/images; \
	done

copy-img:
	mkdir -p html/images
	for i in `find md/images -type f 2>/dev/null`; \
	do \
		cp "$$i" html/images/; \
	done

# Страница с историей изменений документации по журналу git. Её читают и
# Doxygen, и pandoc, поэтому в ней только общая для них разметка. Знаки,
# особые для одного из них (\ @ & $ # < > % |), экранируются обратной
# косой чертой: иначе, например, «@brief» в описании коммита Doxygen
# принял бы за команду.
changelog:
	echo '# История изменений документации {#changelog}' > md/01-changelog.md
	echo >> md/01-changelog.md
	echo '| Дата | Автор | Изменение |' >> md/01-changelog.md
	echo '|---|---|---|' >> md/01-changelog.md
	git log --no-merges --date-order --format='%cd%x09%cN%x09%s' \
	        --date='format-local:%Y-%m-%d %H:%M' $(DOC_PATHS) \
	    | sed -e 's/[\\@&$$#<>%|]/\\&/g' -e 's/\t/ | /g' -e 's/^/| /' -e 's/$$/ |/' \
	    >> md/01-changelog.md

clean:
	rm -rf html latex plantuml-images *.pdf *.epub *.docx md/01-changelog.md *.log tex/*.aux tex/*.fdb_latexmk tex/*.fls tex/*.log symbols.sql last-modified.tex doxy.log Doxyfile.bak *.aux
