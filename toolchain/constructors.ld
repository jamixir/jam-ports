/* jam-link does not know .init_array and .fini_array, the functions to call before and after main, so
 * they go as ordinary data. libc looks for them between these symbols. */
SECTIONS {
	.data.rel.ro.constructors : {
		__init_array_start = .;
		KEEP(*(SORT_BY_INIT_PRIORITY(.init_array.*)))
		KEEP(*(.init_array))
		__init_array_end = .;
		__fini_array_start = .;
		KEEP(*(SORT_BY_INIT_PRIORITY(.fini_array.*)))
		KEEP(*(.fini_array))
		__fini_array_end = .;
	}
} INSERT AFTER .data;
