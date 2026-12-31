/* TinyCC's localtime() is a stub. Decode Unix seconds or milliseconds into
 * a UTC calendar value and let the native clock apply the system timezone. */
static bool leap_year(unsigned year)
{
    return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
}

const char *format_timestamp(const App *app, const char *value, char out[32], bool date)
{
    if (!*value) return value;
    const char *digits = value;
    while (*digits == '0' && digits[1]) ++digits;
    size_t length = 0;
    while (digits[length] >= '0' && digits[length] <= '9') ++length;
    if (digits[length]) return value;
    if (length > 15) return "Unknown time";
    uint64_t seconds = 0;
    for (size_t i = 0; i < length; ++i) seconds = seconds * 10 + digits[i] - '0';
    if (length >= 12) seconds /= 1000;
    if (seconds > 253402300799ULL) return "Unknown time";

    unsigned days = seconds / 86400;
    unsigned remainder = seconds % 86400;
    solar_os_native_datetime_v1_t utc = {
        .year = 1970 + 400 * (days / 146097), .month = 1,
        .weekday = (days + 4) % 7,
        .hour = remainder / 3600, .minute = remainder / 60 % 60,
        .second = remainder % 60, .clock_integrity = 1,
    };
    days %= 146097;
    while (days >= 365U + leap_year(utc.year)) {
        days -= 365U + leap_year(utc.year);
        ++utc.year;
    }
    static const unsigned month_days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    for (unsigned month = 1; month <= 12; ++month) {
        unsigned count = month_days[month - 1] + (month == 2 && leap_year(utc.year));
        if (days < count) { utc.month = month; utc.day = days + 1; break; }
        days -= count;
    }

    solar_os_native_datetime_v1_t local;
    const solar_os_native_clock_api_v1_t *clock = app->clock;
    bool localized = clock && clock->struct_size >= offsetof(solar_os_native_clock_api_v1_t, convert) + sizeof(clock->convert)
        && clock->convert && !clock->convert(SOLAR_OS_NATIVE_CLOCK_LOCAL, &utc, &local);
    const solar_os_native_datetime_v1_t *time = localized ? &local : &utc;
    const char *zone = localized ? "" : " UTC";
    if (date)
        snprintf(out, 32, "%04u-%02u-%02u %02u:%02u%s", time->year, time->month,
                 time->day, time->hour, time->minute, zone);
    else snprintf(out, 32, "%02u:%02u%s", time->hour, time->minute, zone);
    return out;
}
