// Embeds the snapshot blob directly in .rodata.
//
// The alternative is generating a C array with one byte per element, which for
// a multi-MB blob means a ~7MB source file and a slow compile. .incbin is
// instant.
//
// JSVM_SNAPSHOT_FILE is supplied by the Makefile, e.g.
//   -DJSVM_SNAPSHOT_FILE='"build/snapshot.bin"'
//
// Symbols are unmangled, so the C++ side must declare them extern "C".

    .section .rodata

    .globl kJsvmSnapshotData
    .balign 8
kJsvmSnapshotData:
    .incbin JSVM_SNAPSHOT_FILE
kJsvmSnapshotDataEnd:

    .globl kJsvmSnapshotSize
    .balign 4
kJsvmSnapshotSize:
    .long kJsvmSnapshotDataEnd - kJsvmSnapshotData

#if defined(__linux__)
    .section .note.GNU-stack,"",%progbits
#endif
