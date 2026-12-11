/*
 * Host test of the page entry helpers of patches/0004 (bulk_entry(),
 * bulk_entry_page() and the struct bulk_entries functions the normal bulk
 * path builds its pagelist with); included by bulk-probe-test.c, which
 * holds the helpers and check().
 */

/* Form 1: top two bits, page number above the low 8 bits, count in them. */
static void
testEntriesForm1(void)
{
	uint32_t a[600], bus0 = 0x40000000u | 0x8000000u;
	uint64_t phys;
	unsigned int n, pages;

	n = bulk_probe_entries(bus0, 16384, 0, -1, 1, 1, a);
	check("form 1: block at 0x8000000 behind bit 30 gives 0x40800000",
	    n == 1 && a[0] == 0x40800000u);
	n = bulk_probe_entries(0xc8000000u, 16384, 1, -1, 2, 1, a);
	check("form 1: page 1, 2 pages, both top bits", n == 1 &&
	    a[0] == 0xc0800101u);
	n = bulk_probe_entries(0x08000000u, 16384, 0, 0, 2, 1, a);
	check("form 1: count 0, 2 pages, no top bit", n == 2 &&
	    a[0] == 0x00800000u && a[1] == 0x00800100u);
	n = bulk_probe_entries(0x88000000u, 16384, 3, 255, 1, 1, a);
	check("form 1: count 255, bit 31", n == 1 && a[0] == 0x808003ffu);
	check("form 1: count 256 refused",
	    bulk_probe_entries(bus0, 16384, 0, 256, 1, 1, a) == 0);
	n = bulk_probe_entries(bus0, 16384, 0, -1, 600, 1, a);
	check("form 1: 600 pages in runs of 256, 256 and 88", n == 3 &&
	    a[0] == 0x408000ffu && a[1] == 0x408100ffu &&
	    a[2] == 0x40820057u);
	check("form 2 refused",
	    bulk_probe_entries(bus0, 16384, 0, -1, 1, 2, a) == 0);
	check("form -1 refused",
	    bulk_probe_entries(bus0, 16384, 0, -1, 1, -1, a) == 0);
	phys = bulk_entry_page(0xc0800101u, 1, &pages);
	check("form 1: entry 0xc0800101 names 2 pages at 0x8001000",
	    phys == 0x8001000u && pages == 2);
	phys = bulk_entry_page(0x7fffffffu, 1, &pages);
	check("form 1: the page number takes 22 bits",
	    phys == 0x3fffff000ull && pages == 256);
	phys = bulk_entry_page(0xc8001005u, 0, &pages);
	check("form 0: entry 0xc8001005 names 6 pages at 0x8001000",
	    phys == 0x8001000u && pages == 6);
}

/* Entries for count pages from bus address bus, then pages more at far. */
static unsigned int
addPages(uint32_t *a, int form, uint32_t bus, unsigned int count,
    uint32_t far, unsigned int pages)
{
	struct bulk_entries ent;
	unsigned int i;

	bulk_entries_init(&ent, a, form);
	for (i = 0; i < count; i++)
		bulk_entries_page(&ent, bus + i * PAGE_SIZE);
	for (i = 0; i < pages; i++)
		bulk_entries_page(&ent, far + i * PAGE_SIZE);
	return (bulk_entries_end(&ent));
}

/* The top two bits of the address an entry is built from. */
static void
testEntryBus(void)
{
	uint32_t a[4];
	unsigned int n;

	check("entry bus: form 0 keeps the window of the bus address",
	    bulk_entry_bus(0xf1c5a000u, -1, 0) == 0xf1c5a000u);
	check("entry bus: form 1 gets no top bits",
	    bulk_entry_bus(0xf1c5a000u, -1, 1) == 0x31c5a000u);
	check("entry bus: alias 0 clears the top bits in form 0",
	    bulk_entry_bus(0xf1c5a000u, 0, 0) == 0x31c5a000u);
	check("entry bus: alias 3 sets both top bits in form 1",
	    bulk_entry_bus(0x31c5a000u, 3, 1) == 0xf1c5a000u);
	check("entry bus: alias 2 replaces the window in form 0",
	    bulk_entry_bus(0xf1c5a000u, 2, 0) == 0xb1c5a000u);
	check("entry bus: alias 4 is no alias",
	    bulk_entry_bus(0xf1c5a000u, 4, 1) == 0x31c5a000u &&
	    bulk_entry_bus(0xf1c5a000u, 4, 0) == 0xf1c5a000u);
	n = addPages(a, 1, bulk_entry_bus(0xf1c5a000u, -1, 1), 2, 0, 0);
	check("entry bus: 2 pages of form 1 are the page number and count",
	    n == 1 && a[0] == 0x031c5a01u);
}

/* The pagelist of the normal path, page by page, in both forms. */
static void
testPagelistEntries(void)
{
	uint32_t a[32], bus = 0xc8000000u, far = 0xc9000000u;
	unsigned int n;

	n = addPages(a, 0, bus, 0, far, 0);
	check("pagelist: no page, no entry", n == 0);
	n = addPages(a, 0, bus, 1, far, 0);
	check("pagelist form 0: one page", n == 1 && a[0] == 0xc8000000u);
	n = addPages(a, 0, bus, 3, far, 0);
	check("pagelist form 0: 3 pages in a row are one entry", n == 1 &&
	    a[0] == 0xc8000002u);
	n = addPages(a, 0, bus, 2, far, 2);
	check("pagelist form 0: a gap starts an entry", n == 2 &&
	    a[0] == 0xc8000001u && a[1] == 0xc9000001u);
	n = addPages(a, 0, bus, 4097, far, 0);
	check("pagelist form 0: an entry holds 4096 pages", n == 2 &&
	    a[0] == 0xc8000fffu && a[1] == 0xc9000000u);
	n = addPages(a, 1, bus, 1, far, 0);
	check("pagelist form 1: one page", n == 1 && a[0] == 0xc0800000u);
	n = addPages(a, 1, bus, 3, far, 0);
	check("pagelist form 1: 3 pages in a row are one entry", n == 1 &&
	    a[0] == 0xc0800002u);
	n = addPages(a, 1, bus, 2, far, 2);
	check("pagelist form 1: a gap starts an entry", n == 2 &&
	    a[0] == 0xc0800001u && a[1] == 0xc0900001u);
	n = addPages(a, 1, bus, 600, far, 0);
	check("pagelist form 1: an entry holds 256 pages", n == 3 &&
	    a[0] == 0xc08000ffu && a[1] == 0xc08100ffu &&
	    a[2] == 0xc0820057u);
	n = addPages(a, 1, bus + PAGE_SIZE, 1, bus, 1);
	check("pagelist: a page before the last one starts an entry", n == 2 &&
	    a[0] == 0xc0800100u && a[1] == 0xc0800000u);
}
