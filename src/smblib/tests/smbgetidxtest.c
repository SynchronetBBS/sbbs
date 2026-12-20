/* Tests for smb_getmsgidx() lookups by message number, including a message
 * appended to the index after its length was read (or while that length is
 * stale, e.g. a CIFS client's cached file size) */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* smblib.c is included below as a translation unit, with filelength()
 * renamed so a test can make it report the index as shorter than it is */
#define filelength test_filelength
#include "../smblib.c"
#undef filelength
off_t filelength(int fd);

#include "CuTest.h"

#define TEST_SMB_PATH   "/tmp/smbgetidxtest"

static int   stale_fd = -1;     /* file whose length is under-reported */
static off_t stale_bytes;       /* by this many bytes */

off_t test_filelength(int fd)
{
	off_t length = filelength(fd);

	if (fd == stale_fd && length >= stale_bytes)
		length -= stale_bytes;
	return length;
}

static void stale_index(smb_t* smb, int records)
{
	stale_fd = fileno(smb->sid_fp);
	stale_bytes = records * smb_idxreclen(smb);
}

static void fresh_index(void)
{
	stale_fd = -1;
	stale_bytes = 0;
}

static smb_t create_test_smb(CuTest* tc, int count)
{
	remove(TEST_SMB_PATH ".shd");
	remove(TEST_SMB_PATH ".sid");
	remove(TEST_SMB_PATH ".sdt");
	remove(TEST_SMB_PATH ".sda");
	remove(TEST_SMB_PATH ".sha");

	smb_t smb;
	memset(&smb, 0, sizeof(smb));
	SAFECOPY(smb.file, TEST_SMB_PATH);
	smb.retry_time = 1;

	int i = smb_open(&smb);
	CuAssertIntEquals_Msg(tc, smb.last_error, SMB_SUCCESS, i);
	i = smb_create(&smb);
	CuAssertIntEquals_Msg(tc, smb.last_error, SMB_SUCCESS, i);

	for (int n = 0; n < count; n++) {
		const char* body = "body text";
		smbmsg_t    msg;
		memset(&msg, 0, sizeof(msg));
		smb_hfield_str(&msg, SENDER, "tester");
		smb_hfield_str(&msg, RECIPIENT, "All");
		smb_hfield_str(&msg, SUBJECT, "Test message");
		smb_dfield(&msg, TEXT_BODY, strlen(body));
		i = smb_addmsg(&smb, &msg, SMB_SELFPACK, SMB_HASH_SOURCE_NONE, XLAT_NONE
		               , (const uchar*)body, NULL);
		smb_freemsgmem(&msg);
		CuAssertIntEquals_Msg(tc, smb.last_error, SMB_SUCCESS, i);
	}
	return smb;
}

static int lookup(smb_t* smb, uint32_t number, int32_t* offset)
{
	smbmsg_t msg;
	memset(&msg, 0, sizeof(msg));
	msg.hdr.number = number;
	int      result = smb_getmsgidx(smb, &msg);
	if (result == SMB_SUCCESS) {
		if (msg.idx.number != number)
			return -1;
		*offset = msg.idx_offset;
	}
	return result;
}

/* Every message is found at its own index offset, in bases of every size
 * up to a few binary-search levels deep; the next number is not found */
static void Test_LookupEveryNumber(CuTest* tc)
{
	for (int count = 1; count <= 17; count++) {
		smb_t smb = create_test_smb(tc, count);
		for (int n = 1; n <= count; n++) {
			int32_t offset = -1;
			CuAssertIntEquals_Msg(tc, smb.last_error, SMB_SUCCESS, lookup(&smb, n, &offset));
			CuAssertIntEquals(tc, n - 1, offset);
		}
		int32_t offset;
		CuAssertIntEquals(tc, SMB_ERR_NOT_FOUND, lookup(&smb, count + 1, &offset));
		CuAssertTrue(tc, !smb.smbhdr_locked);
		smb_close(&smb);
	}
}

/* Messages beyond the index length read at the start of the lookup are
 * found by reading past it; numbers beyond the real end are still not */
static void Test_LookupPastStaleLength(CuTest* tc)
{
	for (int count = 2; count <= 17; count++) {
		for (int stale = 1; stale < count && stale <= 3; stale++) {
			smb_t smb = create_test_smb(tc, count);
			stale_index(&smb, stale);
			for (int n = 1; n <= count; n++) {
				int32_t offset = -1;
				CuAssertIntEquals_Msg(tc, smb.last_error, SMB_SUCCESS, lookup(&smb, n, &offset));
				CuAssertIntEquals(tc, n - 1, offset);
			}
			int32_t offset;
			CuAssertIntEquals(tc, SMB_ERR_NOT_FOUND, lookup(&smb, count + 1, &offset));
			CuAssertIntEquals(tc, SMB_ERR_NOT_FOUND, lookup(&smb, count + 100, &offset));
			CuAssertTrue(tc, !smb.smbhdr_locked);
			fresh_index();
			smb_close(&smb);
		}
	}
}

/* A partial record past the end (an append in progress) is not a match,
 * and not a read error */
static void Test_PartialRecordPastEnd(CuTest* tc)
{
	smb_t   smb = create_test_smb(tc, 5);
	size_t  idxreclen = smb_idxreclen(&smb);
	off_t   length = filelength(fileno(smb.sid_fp));

	CuAssertIntEquals(tc, 0, chsize(fileno(smb.sid_fp), length - idxreclen / 2));

	int32_t offset = -1;
	CuAssertIntEquals(tc, SMB_SUCCESS, lookup(&smb, 4, &offset));
	CuAssertIntEquals(tc, 3, offset);
	CuAssertIntEquals(tc, SMB_ERR_NOT_FOUND, lookup(&smb, 5, &offset));
	CuAssertTrue(tc, !smb.smbhdr_locked);
	smb_close(&smb);
}

CuSuite* SmbGetIdxTestSuite(void)
{
	CuSuite* suite = CuSuiteNew();
	SUITE_ADD_TEST(suite, Test_LookupEveryNumber);
	SUITE_ADD_TEST(suite, Test_LookupPastStaleLength);
	SUITE_ADD_TEST(suite, Test_PartialRecordPastEnd);
	return suite;
}

int main(void)
{
	CuSuite*  suite = SmbGetIdxTestSuite();
	CuString* output = CuStringNew();

	CuSuiteRun(suite);
	CuSuiteSummary(suite, output);
	CuSuiteDetails(suite, output);
	printf("%s\n", output->buffer);

	int failed = suite->failCount;
	CuSuiteDelete(suite);
	CuStringDelete(output);
	return failed ? 1 : 0;
}
