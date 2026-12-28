"""Mobile Data gets its own key CellDataOn, off by default, for the leo-cell of cell\\data. While the page says "only stored" (kernel without data) its switch
goes on writing CellData, which starts nothing any more. For make_sim.py, last, with HD2_PAGE=apn-next5."""
FOLDER, FILES, INC_FILES, C_FILES = '', (), (), ()
P = 'HD2CellPage.inc'
EDITS = [
    (P, 'enum { CellData, CellRoaming, CellApn, CellUser, CellPassword };', 'enum { CellData, CellRoaming, CellApn, CellUser, CellPassword, CellWish };      /* CellWish: only stored, starts nothing */'),
    (P, '{ @"CellData", @"CellRoaming", @"CellApn", @"CellUser" }', '{ @"CellDataOn", @"CellRoaming", @"CellApn", @"CellUser", nil, @"CellData" }'),
    (P, '@"CELL_TITLE" kind:KindCell key:CellData enabled:YES]];', '@"CELL_TITLE" kind:KindCell key:CellWish enabled:YES]];'),
]
