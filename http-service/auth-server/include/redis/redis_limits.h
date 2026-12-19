#ifndef REDIS_LIMITS_H
#define REDIS_LIMITS_H

/* 1 allowed, 0 daily limit reached, -1 if the counter could not be read. */
int redis_check_limit_email(const char* email, int max_per_day);

int redis_increment_limit_email(const char* email);

#endif
