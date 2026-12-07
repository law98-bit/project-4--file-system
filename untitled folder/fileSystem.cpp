/**
 * Emulates a file system.
 *
 * @author Thomas Reichherzer
 */

#include <stdexcept>
#include <iostream>
#include <string>
using namespace std;
 
#include "fileSystem.hpp"
#include "inode.hpp"

/**
 * Formats the disk.
 *
 * @param diskSizeInKB - the size of the disk in KB
 * @param path - the path of the virtual disk
 *
 * @throw exception if the disk cannot be created or formatted
 */
void FileSystem::format( int diskSizeInKB, string& path )
{
    // create a disk; any exception will be returned to the caller
	const int numInodes = 10;

    if (diskSizeInKB < numInodes + 1)
    {
        throw invalid_argument("Disk is too small");
    }

    _disk = new Disk(diskSizeInKB, path);

    for (int i = 0; i < NUM_INODES; i++)
    {
        _openFiles[i] = NULL;
    }

    int firstFreeBlock = numInodes + 1;

    // Block 0 stores the superblock; the following blocks store inodes.
    SuperBlock superBlock(
        diskSizeInKB,
        numInodes,
        firstFreeBlock
    );

    writeSuperBlock(superBlock);

    string emptyFilename(FILENAME_LENGTH, '\0');

    for (int i = 0; i < numInodes; i++)
    {
        Inode inode(0, 0, 0, emptyFilename);
        writeInode(inode, i + 1);
    }

    for (int i = firstFreeBlock; i < diskSizeInKB; i++)
    {
        char block[BLOCK_SIZE] = {};

        // Each free block stores the number of the next free block.
        int nextBlock = (i == diskSizeInKB - 1) ? -1 : i + 1;

        intToByteArray(nextBlock, block, 0);

        _disk->writeBlock(i, block, BLOCK_SIZE);
    }

}

/**
 * Opens a file by the specified name and returns a file descriptor.
 * 
 * @param name - the name of the file to be opened
 *
 * @returns a file descriptor if the file was successfully opened or NULL, if an error occurred
 */
FD* FileSystem::openf(string& name)
{
	if (name.empty() || name.length() > FILENAME_LENGTH)
    {
        return NULL;
    }

    int openSlot = -1;

    // Find an available file descriptor slot
    for (int i = 0; i < NUM_INODES; i++)
    {
        if (_openFiles[i] == NULL)
        {
            openSlot = i;
            break;
        }
    }

    if (openSlot == -1)
    {
        return NULL;
    }

    SuperBlock* superBlock = NULL;

    try
    {
        superBlock = readSuperBlock();

        int numInodes = superBlock->getNumberOfInodes();
        int inodeBlockNum = -1;

        // Reuse an existing inode when the name is already present.
        for (int i = 0; i < numInodes; i++)
        {
            string emptyFilename = "";
            Inode inode(0, 0, 0, emptyFilename);

            readInode(inode, i + 1);

            string existingName(inode.getFilename().c_str());

            if (inode.getType() != 0 && existingName == name)
            {
                inodeBlockNum = i + 1;
                break;
            }
        }

        // Otherwise, allocate the first unused inode for the new file.
        if (inodeBlockNum == -1)
        {
            for (int i = 0; i < numInodes; i++)
            {
                string emptyFilename = "";
                Inode inode(0, 0, 0, emptyFilename);

                readInode(inode, i + 1);

                if (inode.getType() == 0)
                {
                    Inode newInode(1, 0, 0, name);
                    writeInode(newInode, i + 1);

                    inodeBlockNum = i + 1;
                    break;
                }
            }
        }

        delete superBlock;

        if (inodeBlockNum == -1)
        {
            return NULL;
        }

        // Create the file descriptor
        FD* descriptor = new FD;
        descriptor->inodeBlockNum = inodeBlockNum;
        descriptor->fileptr = 0;

        _openFiles[openSlot] = descriptor;

        return descriptor;
    }
    catch (exception& e)
    {
        delete superBlock;
        return NULL;
    }
}

/**
 * Closes the file given the file descriptor.
 * 
 * @throw exception if an error occurred closing the file
 */
int FileSystem::closef(FD& stream)
{
	for (int i = 0; i < NUM_INODES; i++)
    {
        if (_openFiles[i] == &stream)
        {
            delete _openFiles[i];
            _openFiles[i] = NULL;

            return 0;
        }
    }

	return -1;
}

/**
 * Reads data from a file stream and stores them at the specified location.
 * 
 * @param stream - the file stream to be read
 * @param data - the buffer to store data in
 * @param size - the number of bytes to be read
 * 
 * @throw exception if an error occurred reading from the file
 */
int FileSystem::readf(FD& stream, char* data, int size)
{
	 if (data == NULL || size < 0)
        return -1;

    if (size == 0)
        return 0;

    bool isOpen = false;

    for (int i = 0; i < NUM_INODES; i++)
    {
        if (_openFiles[i] == &stream)
        {
            isOpen = true;
            break;
        }
    }

    if (!isOpen)
        return -1;

    try
    {
        string emptyFilename = "";
        Inode inode(0, 0, 0, emptyFilename);

        readInode(inode, stream.inodeBlockNum);

        int fileSize = inode.getFilesize();

        if (stream.fileptr >= fileSize)
            return 0;

        int remaining = fileSize - stream.fileptr;
        int bytesToRead = (size < remaining) ? size : remaining;
        int bytesRead = 0;

        while (bytesRead < bytesToRead)
        {
            // Convert the byte cursor into a file block and an offset in that block.
            int blockIndex = stream.fileptr / BLOCK_SIZE;
            int blockOffset = stream.fileptr % BLOCK_SIZE;

            int blockNumber = inode.getPointer(blockIndex);

            if (blockNumber == -1)
                break;

            char block[BLOCK_SIZE];
            _disk->readBlock(blockNumber, block);

            int amount = BLOCK_SIZE - blockOffset;

            if (amount > bytesToRead - bytesRead)
                amount = bytesToRead - bytesRead;

            for (int i = 0; i < amount; i++)
            {
                data[bytesRead + i] = block[blockOffset + i];
            }

            bytesRead += amount;
            stream.fileptr += amount;
        }

        return bytesRead;
    }
    catch (exception& e)
    {
        return -1;
    }
}

/**
 * Writes data to a file stream given a file descriptor and data to be written.
 * 
 * @param stream - the file stream to append data
 * @param data - the buffer with data to be written to a file
 * @param size - the number of bytes to be written
 *
 * @throw exception if an error occurred writing to the file
 */
int FileSystem::writef(FD& stream, char* data, int size)
{
	
	if (data == NULL || size < 0)
        return -1;

    if (size == 0)
        return 0;

    bool isOpen = false;

    for (int i = 0; i < NUM_INODES; i++)
    {
        if (_openFiles[i] == &stream)
        {
            isOpen = true;
            break;
        }
    }

    if (!isOpen)
        return -1;

    SuperBlock* superBlock = NULL;

    try
    {
        string emptyFilename = "";
        Inode inode(0, 0, 0, emptyFilename);

        readInode(inode, stream.inodeBlockNum);

        superBlock = readSuperBlock();

        // Writes always append to the end of the file.
        int position = inode.getFilesize();
        stream.fileptr = position;

        int bytesWritten = 0;

        while (bytesWritten < size)
        {
            // Writes append from the current end of the file, allocating blocks as needed.
            int blockIndex = position / BLOCK_SIZE;
            int blockOffset = position % BLOCK_SIZE;

            if (blockIndex >= MAX_POINTERS)
                break;

            int blockNumber = inode.getPointer(blockIndex);

            char block[BLOCK_SIZE] = {};

            // Allocate a new block if necessary.
            if (blockNumber == -1)
            {
                blockNumber = superBlock->getFirstBlockFreeList();

                if (blockNumber == -1)
                    break;

                if (blockNumber <= 0 ||
                    blockNumber >= superBlock->getNumberOfDiskBlocks())
                    throw runtime_error("Invalid free block");

                // Read the next free block address.
                char freeBlock[BLOCK_SIZE];
                _disk->readBlock(blockNumber, freeBlock);

                int nextFreeBlock = byteArrayToInt(freeBlock, 0);

                // Remove this block from the free list.
                superBlock->setFirstBlockOfFreeList(nextFreeBlock);
                writeSuperBlock(*superBlock);

                inode.setPointer(blockNumber, blockIndex);
            }
            else
            {
                // Preserve existing contents in a partially filled block.
                _disk->readBlock(blockNumber, block);
            }

            int amount = BLOCK_SIZE - blockOffset;

            if (amount > size - bytesWritten)
                amount = size - bytesWritten;

            for (int i = 0; i < amount; i++)
            {
                block[blockOffset + i] = data[bytesWritten + i];
            }

            _disk->writeBlock(blockNumber, block, BLOCK_SIZE);

            bytesWritten += amount;
            position += amount;
        }

        // Rebuild the inode with its updated file size.
        string filename = inode.getFilename();

        Inode updatedInode(
            inode.getType(),
            inode.getOwner(),
            position,
            filename
        );

        for (int i = 0; i < MAX_POINTERS; i++)
        {
            updatedInode.setPointer(inode.getPointer(i), i);
        }

        writeInode(updatedInode, stream.inodeBlockNum);

        stream.fileptr = position;

        delete superBlock;

        return bytesWritten;
    }
    catch (exception& e)
    {
        delete superBlock;
        return -1;
    }
}
	 
/**
 * Reads the super block from disk.
 *
 * @return the superBlock from disk
 */
SuperBlock* FileSystem::readSuperBlock( )
{
	char buffer[BLOCK_SIZE];

    // read block and convert it to the superblock
	try {
		_disk->readBlock(0, buffer);
	}
	catch (exception& e) {
		throw runtime_error ("unable to read superblock from disk");
	}
		  
	// read number of disk blocks from block
	int numDiskBlocks = byteArrayToInt(buffer, 0 );
		  
	// read number of inodes from block
	int numInodes =  byteArrayToInt(buffer, 4 );
		  
	// read start of free block to disk
	int firstFreeBlock= byteArrayToInt(buffer,8);

	SuperBlock* superBlock= new SuperBlock(numDiskBlocks,numInodes, firstFreeBlock);
	
	return superBlock;
	
}

/**
 * Writes the super block to disk.
 *
 * @param superBlock - the super block to be written to disk
 */
void FileSystem::writeSuperBlock(SuperBlock& superBlock )
{
	// setup buffer to be written to disk
	char buffer[BLOCK_SIZE] = {};
			
	// write number of disk blocks into buffer
	intToByteArray( superBlock.getNumberOfDiskBlocks(), buffer, 0);
			
	// write number of inodes into buffer
	intToByteArray( superBlock.getNumberOfInodes(), buffer, 4);
	 
    // finish this function
	intToByteArray(superBlock.getFirstBlockFreeList(), buffer, 8);

    try {
        _disk->writeBlock(0, buffer, BLOCK_SIZE);
    }
    catch (exception& e) {
        throw runtime_error("unable to write superblock to disk");
    }
}
	 
/**
 * Reads an Inode from disk.
 *
 * @param inode - the inode to read into
 * @param blockNumber - the block number that holds the inode to be read
 *
*/
void FileSystem::readInode(Inode& inode, int blockNumber)
{
	char block[BLOCK_SIZE];
	
	try {
		// read block containing the Inode
		_disk->readBlock(blockNumber, block);
	} catch (exception& e) {
		throw runtime_error ("unable to read Inode");
	}

	 int type = byteArrayToInt(block, 0);
    int owner = byteArrayToInt(block, 4);
    int filesize = byteArrayToInt(block, 8);

	string filename(block + 12, FILENAME_LENGTH);

    inode = Inode(type, owner, filesize, filename);

    for (int i = 0; i < MAX_POINTERS; i++) {
        int pointer = byteArrayToInt(block, 24 + i * 4);
        inode.setPointer(pointer, i);
    }

}
	 
/**
 * Writes an Inode to disk.
 *
 * @param inode - the inode to be written to disk
 * @param blockNumber - the block number in which the inode will be written
 *
*/
void FileSystem::writeInode(Inode& inode, int blockNumber)
{
	if (blockNumber < 0 || blockNumber >= _disk->getSize())
    {
        throw runtime_error("Invalid inode block number");
    }
	char block[BLOCK_SIZE]={};
	intToByteArray(inode.getType(), block, 0);
	intToByteArray(inode.getOwner(),block, 4);
	intToByteArray(inode.getFilesize(), block, 8);

	string filename = inode.getFilename();

	for(int i = 0; i < FILENAME_LENGTH; i++){
		block [12+i]= filename[i];
	}

	for(int i=0; i< MAX_POINTERS;i++){
		intToByteArray(inode.getPointer(i),block,24+i*4);
	}
	
        _disk->writeBlock(blockNumber, block, BLOCK_SIZE);
   
}
	 
/**
 * Prints the content of the Inodes of the virtual disk to the screen.
 */
void FileSystem::printInodes()
{
	 SuperBlock* superBlock = readSuperBlock();
    int numInodes = superBlock->getNumberOfInodes();
    int freeInodes = 0;
    int usedInodes = 0;

    cout << "\n========== INODES ==========\n";

    for (int i = 0; i < numInodes; i++)
    {
        string emptyFilename = "";
		Inode inode(0, 0, 0, emptyFilename);

        readInode(inode, i + 1);

        cout << "Inode " << i << ": ";

        if (inode.getType() == 0)
        {
            cout << "FREE\n";
            freeInodes++;
        }
        else
        {
            cout << "IN USE\n";
            usedInodes++;
            cout << "  Filename: " << inode.getFilename().c_str() << "\n";
            cout << "  Owner: " << inode.getOwner() << "\n";
            cout << "  File size: " << inode.getFilesize() << " bytes\n";

            cout << "  Data blocks: ";
            for (int j = 0; j < MAX_POINTERS; j++)
            {
                int pointer = inode.getPointer(j);

                if (pointer != -1)
                {
                    cout << pointer << " ";
                }
            }
            cout << "\n";
        }
    }

    cout << "  Free i-nodes: " << freeInodes << "\n";
    cout << "  In-use i-nodes: " << usedInodes << "\n";
    cout << "============================\n";

    delete superBlock;
}

/**
 * Prints the block numbers of disk blocks that are free.
 */
void FileSystem::printFreeBlocks()
{
	 SuperBlock* superBlock = readSuperBlock();

    int currentBlock = superBlock->getFirstBlockFreeList();
    int totalFreeBlocks = 0;
    int usedDataBlocks = 0;
    bool usedDataBlock[NUM_INODES * MAX_POINTERS] = {};

    cout << "\n========== SUPERBLOCK ==========\n";
    cout << "  Total disk blocks: " << superBlock->getNumberOfDiskBlocks() << "\n";
    cout << "  Number of i-nodes: " << superBlock->getNumberOfInodes() << "\n";
    cout << "  First free block: " << superBlock->getFirstBlockFreeList() << "\n";

    // Mark blocks referenced by allocated inodes so data use is counted once.
    for (int i = 0; i < superBlock->getNumberOfInodes(); i++)
    {
        string emptyFilename = "";
        Inode inode(0, 0, 0, emptyFilename);
        readInode(inode, i + 1);

        if (inode.getType() != 0)
        {
            for (int j = 0; j < MAX_POINTERS; j++)
            {
                int blockNumber = inode.getPointer(j);
                if (blockNumber > 0 &&
                    blockNumber < superBlock->getNumberOfDiskBlocks())
                {
                    usedDataBlock[blockNumber] = true;
                }
            }
        }
    }

    for (int i = 0; i < superBlock->getNumberOfDiskBlocks(); i++)
    {
        if (usedDataBlock[i])
        {
            usedDataBlocks++;
        }
    }

    cout << "\n========== FREE BLOCKS ==========\n";

    if (currentBlock == -1)
    {
        cout << "No free blocks available.\n";
    }

    while (currentBlock != -1)
    {
        if (currentBlock <= 0 ||
            currentBlock >= superBlock->getNumberOfDiskBlocks())
        {
            cout << "Invalid free block pointer: " << currentBlock << "\n";
            break;
        }

        char block[BLOCK_SIZE];

        try
        {
            _disk->readBlock(currentBlock, block);
        }
        catch (exception& e)
        {
            cout << "Error reading block " << currentBlock << "\n";
            break;
        }

        cout << "Free block: " << currentBlock << "\n";

        currentBlock = byteArrayToInt(block, 0);
        totalFreeBlocks++;
    }

    cout << "Total free blocks: " << totalFreeBlocks << "\n";
    cout << "Superblock blocks in use: 1\n";
    cout << "I-node blocks in use: " << superBlock->getNumberOfInodes() << "\n";
    cout << "Data blocks in use: " << usedDataBlocks << "\n";

    // Disk space is partitioned into metadata, file data, and the free list.
    int accountedBlocks =
        1 + superBlock->getNumberOfInodes() +
        usedDataBlocks + totalFreeBlocks;
    cout << "Consistency check: " << accountedBlocks << " == "
         << superBlock->getNumberOfDiskBlocks();
    cout << (accountedBlocks == superBlock->getNumberOfDiskBlocks()
             ? " (PASS)\n" : " (FAIL)\n");
    cout << "=================================\n";

    delete superBlock;
}
	 
	 
/**
 * Writes an integer to a byte array.
 *
 * @param value - the integer to be written to a byte array
 * @param buffer - the byte array in which the integer will be written
 * @param pos - the position in the byte array where an integer will be written
 */
void FileSystem::intToByteArray( int value, char* buffer, int pos )
{
	int i;

    for (i = 0; i < 4; i++) {
        int shift = (4 - 1 - i) * 8;
        buffer[i+pos] = (char) (( (unsigned int) value >> shift) & 0xFF);
    }
}

 /**
  * Reads an integer from a byte array at a specific location.
  *
  * @param buffer - the byte array from which an integer will be read
  * @param pos - the position in the array from where an integer will be read
  *
  * @return an integer read from the byte array
 */
int FileSystem::byteArrayToInt( char* buffer, int pos )
{
	int i, value = 0;

    for (i = 0; i < 4; i++) {
		int shift = (4 - 1 - i) * 8;
        value += (buffer[i + pos] & 0x000000FF) << shift;
    }
    return value;
}