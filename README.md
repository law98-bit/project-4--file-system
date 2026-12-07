# COP4634 Project 4: File System
Sienna Thomas, David Owen, Layla Wilson

This project implements a small file system backed by a regular host file that
acts as a virtual disk. It stores a superblock, a fixed table of inodes, file
data blocks, and a linked list of free blocks. Each disk block is 1 KiB, and
each inode stores direct pointers to its file's data blocks.

The implementation supports formatting a virtual disk, opening and closing
files, appending binary data, reading file data, and printing inode, free-block,
and consistency information. The sample program formats a 100-block disk,
prints its initial allocation, writes 2,505 bytes to a test file in two
operations, reopens and verifies the file, and prints the resulting allocation.

## Build and run

Run these commands from the project root:

```sh
make
make run
make clean
```

The test reports whether the disk accounting is consistent and whether the
bytes read match the bytes written.

## Issues and limitations

- The `openf` interface has no read/write mode. It opens an existing file or
  creates it if it does not exist, so it cannot enforce a separate
  “read-only open must fail for a missing file” behavior.
- Formatting currently reserves 10 inode blocks, although the open-file table
  is sized for 100 descriptors. The usable inode count is therefore fixed at
  10 in the current formatter.
- The source directory and sample `main` filename contain spaces and
  parentheses. The Makefile builds from inside that directory to handle those
  paths safely.
