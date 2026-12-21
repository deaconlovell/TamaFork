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


def test_review_of_first_live_run():
    def gr(title, authors, file, subtitle="", raw_authors=None):
        raw = {"title": title, "full_title": title, "authors": raw_authors or authors, "path": file}
        return shown(raw, {"title": title, "subtitle": subtitle, "authors": authors, "series": "", "series_index": ""})
    x = gr("Milk Fed (9781982142513)", ["Broder, Melissa"], "Melissa Broder - Milk Fed.epub", subtitle="A Novel")
    assert (x["title"], x["subtitle"], x["author"]) == ("Milk Fed", "", "Melissa Broder")
    x = gr("On Earth We're Briefly Gorgeous", ["Ocean Vuong"], "Ocean Vuong - On Earth We're Briefly Gorgeous.epub",
           subtitle="A Novel: A Novel")
    assert x["subtitle"] == ""
    x = gr("Crumb", ["Dan Nadel"], "Dan Nadel - Crumb.epub", subtitle="A Cartoonist's Life")
    assert x["subtitle"] == "A Cartoonist's Life"
    # title and author swapped at the source
    x = gr("Donna Tartt", ["The Secret History"], "Donna Tartt - The Secret History.epub")
    assert (x["title"], x["author"]) == ("The Secret History", "Donna Tartt")
    x = gr("O Alquimista", ["The Alchemist"], "Paulo Coelho - The Alchemist.epub")
    assert (x["title"], x["author"]) == ("The Alchemist", "Paulo Coelho")
    # the title names its real author
    x = gr("Crush - Richard Siken", ["Selu N. Bartocquteh"], "Richard Siken/Crush/Richard Siken - Crush.epub")
    assert (x["title"], x["subtitle"], x["author"]) == ("Crush", "", "Richard Siken")
    # Grimmory lists the same people in another order: keep the book's order
    x = gr("Frantumaglia", ["Ann Goldstein", "Elena Ferrante"], "Elena Ferrante - Frantumaglia.epub",
           raw_authors=["Elena Ferrante", "Ann Goldstein"])
    assert x["author"] == "Elena Ferrante, Ann Goldstein"
    x = gr("Fodor's European Cruise Ports of Call", ["Fodor's Travel Guides (Firm)"], "x - y.epub")
    assert x["author"] == "Fodor's Travel Guides"


def test_swapped_with_foreign_file_title():
    raw = {"title": "Paulo Coelho", "full_title": "Paulo Coelho", "authors": ["The Alchemist"],
           "path": "Paulo Coelho/O Alquimista/Paulo Coelho - O Alquimista.epub"}
    x = shown(raw, None)
    assert (x["title"], x["author"]) == ("The Alchemist", "Paulo Coelho")
    raw = {"title": "Fodor's European Cruise Ports of Call", "authors": ["Fodor's Travel Guides"],
           "path": "Fodor's Travel Guides (Firm) - Fodor's European Cruise Ports of Call.epub"}
    assert shown(raw, None)["author"] == "Fodor's Travel Guides"
