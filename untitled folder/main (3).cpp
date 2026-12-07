/**
 * A test program to test the file system.
 *
 * @author Thomas Reichherzer
 */

#include <string>
 
#include "fileSystem.hpp"

using namespace std;

/**
 * A test program for testing file system operations.
 *
 * @param args - a list of arguments
*/
int main(int argc, char* argv[])
{
	FileSystem fileSystem;

    // Format a 100-block virtual disk and display its initial allocation.
    string filename = "./disk1.bin";
	
	fileSystem.format( 100, filename );

    cout << "\nFormatting complete.\n";
    cout << "Displaying superblock, i-node, and free-block information:\n";
    fileSystem.printInodes();
    fileSystem.printFreeBlocks();

    // Write two binary chunks to verify that writes append across block boundaries.
    string testFilename = "test.bin";
    FD* writer = fileSystem.openf(testFilename);
    if (writer == NULL)
    {
        cout << "ERROR: unable to create test.bin\n";
        return 1;
    }

    // Generate non-text byte patterns so the test checks binary data, not strings.
    char firstData[1200];
    char secondData[1305];
    for (int i = 0; i < 1200; i++)
    {
        firstData[i] = (char)((i % 251));
    }
    for (int i = 0; i < 1305; i++)
    {
        secondData[i] = (char)((i * 7) % 251);
    }

    int firstWritten = fileSystem.writef(*writer, firstData, 1200);
    int secondWritten = fileSystem.writef(*writer, secondData, 1305);
    if (firstWritten != 1200 || secondWritten != 1305)
    {
        cout << "ERROR: append write failed\n";
        fileSystem.closef(*writer);
        return 1;
    }

    cout << "\nWrote " << firstWritten + secondWritten
         << " bytes in two append operations.\n";

    if (fileSystem.closef(*writer) != 0)
    {
        cout << "ERROR: unable to close test.bin\n";
        return 1;
    }

    cout << "Closed test.bin; it should remain in the i-node directory.\n";

    // Reopen the persistent file and compare every byte with the written chunks.
    FD* reader = fileSystem.openf(testFilename);
    if (reader == NULL)
    {
        cout << "ERROR: unable to reopen test.bin\n";
        return 1;
    }

    char readData[2505];
    int bytesRead = fileSystem.readf(*reader, readData, 2505);
    if (bytesRead != 2505)
    {
        cout << "ERROR: read failed; read " << bytesRead << " bytes\n";
        fileSystem.closef(*reader);
        return 1;
    }

    bool dataMatches = true;
    for (int i = 0; i < 1200; i++)
    {
        if (readData[i] != firstData[i])
        {
            dataMatches = false;
            break;
        }
    }
    for (int i = 1200; i < 2505; i++)
    {
        if (readData[i] != secondData[i - 1200])
        {
            dataMatches = false;
            break;
        }
    }

    cout << "Read " << bytesRead << " bytes; data "
         << (dataMatches ? "matches" : "does not match") << ".\n";

    fileSystem.closef(*reader);

    cout << "\nPost-I/O status:\n";
    fileSystem.printInodes();
    fileSystem.printFreeBlocks();

    (void)argc;
    (void)argv;
	return 0;
}
