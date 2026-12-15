@CLEAR@
nc @LR@ h@LIB@
nc @DR@ h@DIR@
nc⁄File yh@FILE_NAME@
nc≥Date h@FILE_DATE@ ncSize h@FILE_SIZE@ ncCost h@FILE_COST@
@IFSET:FILE_DESC@nc≥h@FILE_DESC|I>@
@ENDIF@@IFSET:FILE_CRC32@nc≥CRC  h@FILE_CRC32@
@ENDIF@@IFSET:FILE_MD5@nc≥MD5  h@FILE_MD5@
@ENDIF@nc≥ULed h@FILE_DATE_ULED@@IFSET:FILE_UPLOADER@ ncby h@FILE_UPLOADER@@ENDIF@
nc¿DLed h@FILE_TIMES_DLED@ nctimes, last h@FILE_DATE_DLED@
@CRLF@