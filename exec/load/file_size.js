// file_size.js

// Function for returning a string representation of a file size

function file_size_str(size, bytes, precision)
{
	if(precision !== undefined)
		return file_size_float(size, /* unit: */bytes, precision);
	if(bytes) {
		if(size < 1000)        /* Bytes */
			return format("%ldB",size);
		if(size<10000)         /* Bytes with comma */
			return format("%ld,%03ldB",(size/1000),(size%1000));
	}
	if(size == 0)
		return "0K";
	if(size <= 1024)
		return "1K";
	size = size/1024;
	if(size<1000)  /* KB */
		return format("%ldK", Math.round(size));
	if(size<100000)  /* KB With comma */
		return format("%ld,%03ldK",(size/1000),(size%1000));
	size = size/1024;
	if(size<1000)   /* MB */
		return format("%ldM",size);
	if(size<100000) /* MB With comma */
		return format("%ld,%03ldM",(size/1000),(size%1000));
	size = size/1024;
	if(size<1000)   /* GB */
		return format("%ldG",size);
	if(size<100000)  /* GB With comma */
		return format("%ld,%03ldG",(size/1000),(size%1000));
	size = size/1024;
	if(size<1000)   /* TB (Yeah, right) */
		return format("%ldT",size);
	if(size<100000) /* TB With comma (Whee!) */
		return format("%ld,%03ldT",(size/1000),(size%1000));
	size = size/1024;
	if(size<1000)   /* PB (Snicker) */
		return format("%ldP",size);
	if(size<100000) /* PB With comma (Cough!) */
		return format("%ld,%03ldP",(size/1000),(size%1000));
	/* Heck, let's go all the way! */
	size = size/1024;
	if(size<1000)   /* EB */
		return format("%ldE",size);
	if(size<100000) /* EB With comma */
		return format("%ld,%03ldE",(size/1000),(size%1000));
	size = size/1024;
	if(size<1000)   /* ZB */
		return format("%ldZ",size);
	if(size<100000) /* ZB With comma */
		return format("%ld,%03ldZ",(size/1000),(size%1000));
	size = size/1024;
	if(size<1000)   /* YB */
		return format("%ldY",size);
	if(size<1000000) /* YB With comma */
		return format("%ld,%03ldY",(size/1000),(size%1000));

	return "Too damn big to download.";
}

// ported from xpdev/genwrap.c byte_estimate_to_str()
// A value that rounds up to 1024 of a unit is expressed in the next larger
// unit instead (e.g. "1.0M", not "1024.0K")
function file_size_float(size, unit, precision)
{
	var suffix = "KMGT";
	var divisor = Math.pow(1024, suffix.length);
	var i;

	for(i = suffix.length - 1; i >= 0; i--, divisor /= 1024) {
		if(size >= divisor || unit == divisor)
			break;
	}
	if(i < 0)
		return format("%ld", size);
	var str = format("%1.*f", precision, size / divisor);
	if(i < suffix.length - 1 && parseFloat(str) >= 1024) {
		i++;
		divisor *= 1024;
		str = format("%1.*f", precision, size / divisor);
	}
	return str + suffix.charAt(i);
}
