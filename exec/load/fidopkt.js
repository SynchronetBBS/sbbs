/* FTN packet header formats shared by FIDO.Packet and the FTS-0001 mailer.
 * The input is a binary string with one character per octet. */
var FidoPkt = {
	type:{
		TWO:0,      // FTS-0001
		TWO_PLUS:1, // FSC-0039, FSC-0048
		TWO_TWO:2   // FSC-0045
	},

	detect:function(header)
	{
		if (header.length < 58 || header.substr(18, 2) !== "\x02\x00")
			return undefined;
		// A Type-2.2 origin domain can look like valid capability words.
		// Its reserved bytes include the day of the month in other formats.
		if (header.substr(16, 2) === "\x02\x00" && /^\x00{8}$/.test(header.substr(8, 8)))
			return this.type.TWO_TWO;
		// FSC-0039 byte-swaps the validation copy and ignores bit 15.
		if ((header.charCodeAt(44) & 1) && header.charCodeAt(44) === header.charCodeAt(41)
		    && (header.charCodeAt(45) & 0x7f) === (header.charCodeAt(40) & 0x7f))
			return this.type.TWO_PLUS;
		return this.type.TWO;
	}
};
