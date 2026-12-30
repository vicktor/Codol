package xyz.bauber.codol

import org.junit.Test

class CompanionTest {
    @Test fun weather() = checkWeather()
    @Test fun notices() = checkNotificationPolicy()
    @Test fun packets() = checkWire()
}
