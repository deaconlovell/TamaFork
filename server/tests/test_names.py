"""Catalog names: the cases found in the live catalog on 21 Dec 2026 (Grimmory record + file name)."""
from tama_music.names import shown, flip_name, split_people, title_case


def g(title, authors, file, subtitle="", series="", idx=""):
    raw = {"title": title, "full_title": title, "authors": authors, "author": ", ".join(authors),
           "path": file, "series": "", "series_index": ""}
    grim = {"title": title, "subtitle": subtitle, "authors": authors, "series": series, "series_index": idx}
    return shown(raw, grim), shown(raw, None)


def check(title, authors, file, want_title, want_author, want_series="", want_index="", want_sub=None, **kw):
    for got in g(title, authors, file, **kw):
        assert got["title"] == want_title, got
        assert got["author"] == want_author, got
        if want_series or kw.get("series") is None:
            pass
        if want_sub is not None:
            assert got["subtitle"] == want_sub, got
    return g(title, authors, file, **kw)[0]


def test_last_first():
    check("Babel : Or the Necessity of Violence: an Arcane History of the Oxford Translators' Revolution (9780063021440)",
          ["Kuang, R. F."], "R. F. Kuang/Babel/R. F. Kuang - Babel.epub", "Babel", "R. F. Kuang")
    check("The Song of Achilles", ["Miller, Madeline"], "Madeline Miller - The Song of Achilles.epub",
          "The Song of Achilles", "Madeline Miller")
    check("The Rook: A Novel", ["O'Malley, Daniel"], "Daniel O'Malley - The Rook.epub", "The Rook", "Daniel O'Malley", want_sub="")
    check("Little Bosses Everywhere", ["Read,Bridget"], "Bridget Read - Little Bosses Everywhere.epub",
          "Little Bosses Everywhere", "Bridget Read")


def test_several_people_stay():
    assert split_people("Ezra Klein, Derek Thompson") == ["Ezra Klein", "Derek Thompson"]
    assert flip_name("Ezra Klein, Derek Thompson") == "Ezra Klein, Derek Thompson"
    check("Abundance", ["Ezra Klein, Derek Thompson"], "Ezra Klein - Abundance.epub", "Abundance", "Ezra Klein, Derek Thompson")
    assert flip_name("Le Guin, Ursula K.") == "Ursula K. Le Guin"
    assert flip_name("García Márquez, Gabriel") == "Gabriel García Márquez"


def test_author_as_title():
    check("Eugenides, Jeffrey - The Virgin Suicides", ["Eugenides, Jeffrey"],
          "Jeffrey Eugenides/The Virgin Suicides/Jeffrey Eugenides - The Virgin Suicides.epub",
          "The Virgin Suicides", "Jeffrey Eugenides", want_sub="")
    got = check("Golding, William - The Lord of The Flies", ["Golding, William"], "William Golding - Lord of the Flies.epub",
                "The Lord of The Flies", "William Golding", want_sub="", idx="1")
    assert got["series"] == "" and got["series_index"] == ""


def test_missing_author_and_title():
    check("Miami - Joan Didion", ["Unknown"], "Joan Didion/Miami (Classics of Reportage)/Joan Didion - Miami (Classics of Reportage).epub",
          "Miami", "Joan Didion", want_sub="")
    check("Untitled", [], "Some Author/A Real Book/Some Author - A Real Book.epub", "A Real Book", "Some Author")


def test_file_name_title():
    check("04.Die.My.Love.2007", ["Casey, Kathryn"], "Kathryn Casey/Die, My Love/Kathryn Casey - Die, My Love.epub",
          "Die, My Love", "Kathryn Casey")
    check("04.Die.My.Love.2007", ["Casey, Kathryn"], "odd/04.Die.My.Love.2007.epub", "Die My Love", "Kathryn Casey")


def test_series_tags():
    got = check("[Valdemar 11] • [Vows and Honor 01] • The Oathbound", ["Lackey, Mercedes"],
                "Mercedes Lackey - The Oathbound (Vows and Honor #1).epub", "The Oathbound", "Mercedes Lackey")
    for x in g("[Valdemar 11] • [Vows and Honor 01] • The Oathbound", ["Lackey, Mercedes"],
               "Mercedes Lackey - The Oathbound (Vows and Honor #1).epub"):
        assert (x["series"], x["series_index"]) == ("Vows and Honor", "1"), x
    got = check("God of Malice", ["Rina Kent"], "Rina Kent - God of Malice.epub", "God of Malice", "Rina Kent",
                series="Legacy of Gods", idx="1.0")
    assert got["series_index"] == "1"


def test_subtitle_and_edition():
    check("Who Cooked the Last Supper? · the Women's History of the World", ["Miles, Rosalind"],
          "Rosalind Miles - Who Cooked the Last Supper.epub", "Who Cooked the Last Supper?", "Rosalind Miles",
          want_sub="The Women's History of the World")
    check("Walking Through Clear Water in a Pool Painted Black, new edition", ["Cookie Mueller"],
          "Cookie Mueller - Walking Through Clear Water in a Pool Painted Black, new edition.epub",
          "Walking Through Clear Water in a Pool Painted Black", "Cookie Mueller")


def test_misspelled_author_and_caps():
    check("1984", ["George Orwel"], "George Orwell/1984/George Orwell - 1984.epub", "1984", "George Orwell")
    check("THE HUNGER GAMES", ["Suzanne Collins"], "Suzanne Collins - The Hunger Games.epub", "The Hunger Games", "Suzanne Collins")
    assert title_case("SPQR") == "SPQR"


def test_publisher_file_name_does_not_win():
    # Shelfarr's "My Brilliant Friend" pack is named after a publisher: the book's own author stays
    check("My Brilliant Friend", ["Elena Ferrante"], "Trivion Books - My Brilliant Friend (9).epub",
          "My Brilliant Friend", "Elena Ferrante")
    check("The Beach at Night", ["Elena Ferrante"], "Trivion Books - My Brilliant Friend (6).epub",
          "The Beach at Night", "Elena Ferrante")


def test_grimmory_edit_wins():
    raw = {"title": "1984", "full_title": "1984", "authors": ["George Orwel"], "path": "x/1984.epub"}
    got = shown(raw, {"title": "Nineteen Eighty-Four", "authors": ["George Orwell"], "series": "", "series_index": ""})
    assert (got["title"], got["author"]) == ("Nineteen Eighty-Four", "George Orwell")
