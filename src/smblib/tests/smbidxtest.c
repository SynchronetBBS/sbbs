/* Test for smb_new_msghdr index auto-repair (SHORT and LONG corruption cases) */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "smblib.h"
#include "genwrap.h"	/* xp_timer() */
#include "CuTest.h"

#define TEST_SMB_PATH   "smbidxtest"

static int add_test_msg(smb_t* smb, const char* from, const char* subj, const char* body)
{
	smbmsg_t msg;
	memset(&msg, 0, sizeof(msg));
	smb_hfield_str(&msg, SENDER, from);
	smb_hfield_str(&msg, RECIPIENT, "All");
	smb_hfield_str(&msg, SUBJECT, subj);
	smb_dfield(&msg, TEXT_BODY, strlen(body));
	int result = smb_addmsg(smb, &msg, SMB_SELFPACK, SMB_HASH_SOURCE_NONE, XLAT_NONE,
	                        (const uchar*)body, NULL);
	smb_freemsgmem(&msg);
	return result;
}

/* Create a fresh msgbase with N messages; return opened smb */
static smb_t create_test_smb(CuTest* tc, int count)
{
	/* Remove any stale files */
	remove(TEST_SMB_PATH ".shd");
	remove(TEST_SMB_PATH ".sid");
	remove(TEST_SMB_PATH ".sdt");
	remove(TEST_SMB_PATH ".sda");
	remove(TEST_SMB_PATH ".sha");

	smb_t smb;
	memset(&smb, 0, sizeof(smb));
	SAFECOPY(smb.file, TEST_SMB_PATH);
	smb.retry_time = 10;

	int i = smb_open(&smb);
	CuAssertIntEquals_Msg(tc, smb.last_error, SMB_SUCCESS, i);
	/* smb_addmsg auto-calls smb_create if .shd is empty, but do it explicitly to be safe */
	if (filelength(fileno(smb.shd_fp)) < 1) {
		i = smb_create(&smb);
		CuAssertIntEquals_Msg(tc, smb.last_error, SMB_SUCCESS, i);
	}

	for (int n = 0; n < count; n++) {
		char subj[32];
		safe_snprintf(subj, sizeof(subj), "Test message %d", n + 1);
		i = add_test_msg(&smb, "tester", subj, "body text");
		CuAssertIntEquals_Msg(tc, smb.last_error, SMB_SUCCESS, i);
	}
	return smb;
}

/* Corrupt .sid by truncating one index record off the end */
static void truncate_sid_by(CuTest* tc, smb_t* smb, int records)
{
	size_t idxreclen = smb_idxreclen(smb);
	off_t  sidlen = filelength(fileno(smb->sid_fp));
	CuAssertIntEquals_Msg(tc, "truncating .sid", 0
	                      , chsize(fileno(smb->sid_fp), sidlen - (records * idxreclen)));
}

/* Corrupt .sid by appending one extra (zeroed) index record */
static void extend_sid_by(smb_t* smb, int records)
{
	size_t idxreclen = smb_idxreclen(smb);
	fseek(smb->sid_fp, 0, SEEK_END);
	uchar  zero[64] = {0};
	for (int n = 0; n < records; n++)
		fwrite(zero, idxreclen, 1, smb->sid_fp);
	fflush(smb->sid_fp);
}

/*
 * SHORT case: .sid is 1 record shorter than total_msgs expects.
 * smb_new_msghdr should auto-correct total_msgs and proceed.
 */
void Test_ShortIndexByOne(CuTest* tc)
{
	smb_t smb = create_test_smb(tc, 5);
	CuAssertIntEquals(tc, 5, (int)smb.status.total_msgs);

	truncate_sid_by(tc, &smb, 1);

	/* Next add should auto-repair and succeed */
	int i = add_test_msg(&smb, "tester", "After repair", "body");
	CuAssertIntEquals_Msg(tc, smb.last_error, SMB_SUCCESS, i);

	/* Re-read status: should reflect 5 msgs (4 surviving + 1 new) */
	smb_getstatus(&smb);  /* re-read from disk to verify */
	CuAssertIntEquals(tc, 5, (int)smb.status.total_msgs);

	smb_close(&smb);
}

/*
 * SHORT case: .sid is 2 records shorter than total_msgs expects.
 */
void Test_ShortIndexByTwo(CuTest* tc)
{
	smb_t smb = create_test_smb(tc, 6);

	truncate_sid_by(tc, &smb, 2);

	int   i = add_test_msg(&smb, "tester", "After repair", "body");
	CuAssertIntEquals_Msg(tc, smb.last_error, SMB_SUCCESS, i);

	smb_getstatus(&smb);  /* re-read from disk to verify */
	CuAssertIntEquals(tc, 5, (int)smb.status.total_msgs);  /* 4 surviving + 1 new */

	smb_close(&smb);
}

/*
 * LONG case: .sid has 1 extra orphan record beyond total_msgs.
 * smb_new_msghdr should truncate the orphan and proceed.
 */
void Test_LongIndexByOne(CuTest* tc)
{
	smb_t smb = create_test_smb(tc, 5);

	extend_sid_by(&smb, 1);

	int   i = add_test_msg(&smb, "tester", "After repair", "body");
	CuAssertIntEquals_Msg(tc, smb.last_error, SMB_SUCCESS, i);

	smb_getstatus(&smb);  /* re-read from disk to verify */
	CuAssertIntEquals(tc, 6, (int)smb.status.total_msgs);  /* original 5 + 1 new */

	smb_close(&smb);
}

/*
 * Large mismatch (3+ records short): should still return SMB_ERR_FILE_LEN.
 */
void Test_LargeCorruptionFails(CuTest* tc)
{
	smb_t smb = create_test_smb(tc, 6);

	truncate_sid_by(tc, &smb, 3);

	int   i = add_test_msg(&smb, "tester", "Should fail", "body");
	CuAssertIntEquals(tc, SMB_ERR_FILE_LEN, i);

	smb_close(&smb);
}

/*
 * No corruption: normal add should still work.
 */
void Test_NoCorruption(CuTest* tc)
{
	smb_t smb = create_test_smb(tc, 3);

	int   i = add_test_msg(&smb, "tester", "Normal", "body");
	CuAssertIntEquals_Msg(tc, smb.last_error, SMB_SUCCESS, i);

	smb_getstatus(&smb);  /* re-read from disk to verify */
	CuAssertIntEquals(tc, 4, (int)smb.status.total_msgs);

	smb_close(&smb);
}

/*
 * An index record pointing at another message's header: smb_getmsghdr() reads
 * whatever is at the offset, smb_getmsghdr_for_idx() refuses it.
 */
void Test_HeaderOfAnotherMessageIsRefused(CuTest* tc)
{
	smb_t    smb = create_test_smb(tc, 3);
	smbmsg_t msg;
	smbmsg_t other;

	memset(&msg, 0, sizeof(msg));
	msg.hdr.number = 2;
	CuAssertIntEquals_Msg(tc, smb.last_error, SMB_SUCCESS, smb_getmsgidx(&smb, &msg));
	CuAssertIntEquals_Msg(tc, smb.last_error, SMB_SUCCESS, smb_getmsghdr_for_idx(&smb, &msg));
	CuAssertIntEquals(tc, 2, (int)msg.hdr.number);
	CuAssertStrEquals(tc, "Test message 2", msg.subj);
	smb_freemsgmem(&msg);

	memset(&other, 0, sizeof(other));
	other.hdr.number = 3;
	CuAssertIntEquals_Msg(tc, smb.last_error, SMB_SUCCESS, smb_getmsgidx(&smb, &other));
	msg.idx.offset = other.idx.offset;

	CuAssertIntEquals(tc, SMB_ERR_HDR_NUMBER, smb_getmsghdr_for_idx(&smb, &msg));
	CuAssertIntEquals(tc, 2, (int)msg.idx.number);
	CuAssertIntEquals(tc, 0, (int)msg.total_hfields);

	CuAssertIntEquals_Msg(tc, smb.last_error, SMB_SUCCESS, smb_getmsghdr(&smb, &msg));
	CuAssertIntEquals(tc, 3, (int)msg.hdr.number);
	smb_freemsgmem(&msg);

	smb_close(&smb);
}

/* An index record may only be written to its own message's slot (mark_replied_in() once overwrote record 0) */
static void check_index_intact(CuTest* tc, smb_t* smb, int count)
{
	smbmsg_t msg;

	for (int n = 1; n <= count; n++) {
		memset(&msg, 0, sizeof(msg));
		msg.idx_offset = n - 1;
		CuAssertIntEquals_Msg(tc, smb->last_error, SMB_SUCCESS, smb_getmsgidx(smb, &msg));
		CuAssertIntEquals(tc, n, (int)msg.idx.number);
	}
}

static void Test_PutMsgIdxRefusesAnotherMessagesSlot(CuTest* tc)
{
	smb_t    smb = create_test_smb(tc, 3);
	smbmsg_t msg;
	smbmsg_t bare;

	memset(&msg, 0, sizeof(msg));
	msg.hdr.number = 3;
	CuAssertIntEquals_Msg(tc, smb.last_error, SMB_SUCCESS, smb_getmsgidx(&smb, &msg));
	CuAssertIntEquals(tc, 2, (int)msg.idx_offset);

	/* idx_offset 0 is record 0, which belongs to message #1 */
	msg.idx_offset = 0;
	CuAssertIntEquals(tc, SMB_ERR_HDR_NUMBER, smb_putmsgidx(&smb, &msg));
	check_index_intact(tc, &smb, 3);

	/* Only the index record is known, so idx_offset is left at 0 */
	memset(&bare, 0, sizeof(bare));
	bare.idx = msg.idx;
	CuAssertIntEquals_Msg(tc, smb.last_error, SMB_SUCCESS, smb_lockmsghdr(&smb, &bare));
	CuAssertIntEquals_Msg(tc, smb.last_error, SMB_SUCCESS, smb_getmsghdr(&smb, &bare));
	bare.hdr.attr |= MSG_REPLIED;
	bare.idx.attr = bare.hdr.attr;
	CuAssertIntEquals(tc, SMB_ERR_HDR_NUMBER, smb_putmsg(&smb, &bare));
	smb_unlockmsghdr(&smb, &bare);
	smb_freemsgmem(&bare);
	check_index_intact(tc, &smb, 3);

	smb_close(&smb);
}

/* The guard must not get in the way of a proper update */
static void Test_UpdateMsgStillWrites(CuTest* tc)
{
	smb_t    smb = create_test_smb(tc, 3);
	smbmsg_t msg;

	memset(&msg, 0, sizeof(msg));
	msg.hdr.number = 3;
	CuAssertIntEquals_Msg(tc, smb.last_error, SMB_SUCCESS, smb_getmsgidx(&smb, &msg));
	CuAssertIntEquals_Msg(tc, smb.last_error, SMB_SUCCESS, smb_getmsghdr(&smb, &msg));
	msg.hdr.attr |= MSG_REPLIED;
	msg.idx.attr = msg.hdr.attr;
	CuAssertIntEquals_Msg(tc, smb.last_error, SMB_SUCCESS, smb_updatemsg(&smb, &msg));
	smb_freemsgmem(&msg);

	check_index_intact(tc, &smb, 3);
	memset(&msg, 0, sizeof(msg));
	msg.hdr.number = 3;
	CuAssertIntEquals_Msg(tc, smb.last_error, SMB_SUCCESS, smb_getmsgidx(&smb, &msg));
	CuAssertTrue(tc, (msg.idx.attr & MSG_REPLIED) != 0);

	smb_close(&smb);
}

/* Another process (or host) rewrites the index after this handle has read it:
 * the guard must compare against the file, not this handle's buffered copy */
static void Test_PutMsgIdxSeesIndexChangedByAnotherHandle(CuTest* tc)
{
	smb_t    smb = create_test_smb(tc, 3);
	smbmsg_t msg;
	idxrec_t idx;
	FILE*    fp;

	memset(&msg, 0, sizeof(msg));
	msg.hdr.number = 3;
	CuAssertIntEquals_Msg(tc, smb.last_error, SMB_SUCCESS, smb_getmsgidx(&smb, &msg));
	CuAssertIntEquals(tc, 2, (int)msg.idx_offset);

	fp = fopen(TEST_SMB_PATH ".sid", "r+b");
	CuAssertPtrNotNull(tc, fp);
	CuAssertIntEquals(tc, 0, fseek(fp, 2 * sizeof(idx), SEEK_SET));
	CuAssertIntEquals(tc, 1, (int)fread(&idx, sizeof(idx), 1, fp));
	idx.number = 99;
	CuAssertIntEquals(tc, 0, fseek(fp, 2 * sizeof(idx), SEEK_SET));
	CuAssertIntEquals(tc, 1, (int)fwrite(&idx, sizeof(idx), 1, fp));
	fclose(fp);

	CuAssertIntEquals(tc, SMB_ERR_HDR_NUMBER, smb_putmsgidx(&smb, &msg));
	smb_close(&smb);
}

/* smb_open_index() sets the same retry defaults as smb_open(), but keeps the caller's values */
static void Test_OpenIndexSetsRetryDefaults(CuTest* tc)
{
	smb_t smb = create_test_smb(tc, 1);
	smb_close(&smb);

	memset(&smb, 0, sizeof(smb));
	SAFECOPY(smb.file, TEST_SMB_PATH);
	CuAssertIntEquals(tc, SMB_SUCCESS, smb_open_index(&smb));
	CuAssertIntEquals(tc, 10, smb.retry_time);
	CuAssertIntEquals(tc, 100, smb.retry_delay);
	smb_close(&smb);

	smb.retry_time = 3;
	smb.retry_delay = 20;
	CuAssertIntEquals(tc, SMB_SUCCESS, smb_open_index(&smb));
	CuAssertIntEquals(tc, 3, smb.retry_time);
	CuAssertIntEquals(tc, 20, smb.retry_delay);
	smb_close(&smb);
}

/* A wait between retries always sleeps, but not for long, whatever the retry_delay value */
static void Test_RetryWaitIsLimited(CuTest* tc)
{
	smb_t  smb;
	double start;
	double elapsed;

	memset(&smb, 0, sizeof(smb));
	start = xp_timer();
	for (int i = 1; i <= 50; i++)
		smb_retry_wait(&smb, 1);
	elapsed = xp_timer() - start;
	CuAssertTrue(tc, elapsed >= 0.045);

	smb.retry_delay = UINT32_MAX; /* e.g. set to -1 by a script */
	start = xp_timer();
	smb_retry_wait(&smb, 1);
	elapsed = xp_timer() - start;
	CuAssertTrue(tc, elapsed < 2.0);
}

CuSuite* SmbIdxTestSuite(void)
{
	CuSuite* suite = CuSuiteNew();
	SUITE_ADD_TEST(suite, Test_HeaderOfAnotherMessageIsRefused);
	SUITE_ADD_TEST(suite, Test_PutMsgIdxRefusesAnotherMessagesSlot);
	SUITE_ADD_TEST(suite, Test_UpdateMsgStillWrites);
	SUITE_ADD_TEST(suite, Test_PutMsgIdxSeesIndexChangedByAnotherHandle);
	SUITE_ADD_TEST(suite, Test_NoCorruption);
	SUITE_ADD_TEST(suite, Test_ShortIndexByOne);
	SUITE_ADD_TEST(suite, Test_ShortIndexByTwo);
	SUITE_ADD_TEST(suite, Test_LongIndexByOne);
	SUITE_ADD_TEST(suite, Test_LargeCorruptionFails);
	SUITE_ADD_TEST(suite, Test_OpenIndexSetsRetryDefaults);
	SUITE_ADD_TEST(suite, Test_RetryWaitIsLimited);
	return suite;
}

int main(void)
{
	CuSuite*  suite = SmbIdxTestSuite();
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
