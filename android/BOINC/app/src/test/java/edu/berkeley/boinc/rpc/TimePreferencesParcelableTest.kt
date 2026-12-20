/*
 * This file is part of BOINC.
 * http://boinc.berkeley.edu
 * Copyright (C) 2020 University of California
 *
 * BOINC is free software; you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License
 * as published by the Free Software Foundation,
 * either version 3 of the License, or (at your option) any later version.
 *
 * BOINC is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with BOINC.  If not, see <http://www.gnu.org/licenses/>.
 */
package edu.berkeley.boinc.rpc

import android.os.Parcel
import org.junit.Assert
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner

@RunWith(RobolectricTestRunner::class)
class TimePreferencesParcelableTest {
    @Test
    fun `Test Creator createFromParcel()`() {
        val expected = TimePreferences()
        val parcel = Parcel.obtain()
        expected.writeToParcel(parcel, expected.describeContents())

        // Reset parcel for reading.
        parcel.setDataPosition(0)
        val actual = TimePreferences.CREATOR.createFromParcel(parcel)
        Assert.assertEquals(expected, actual)
    }

    @Test
    fun `Test Creator newArray()`() {
        val array = TimePreferences.CREATOR.newArray(2)
        Assert.assertNotNull(array)
        Assert.assertEquals(2, array.size)
    }

    @Test
    fun `Test Creator createFromParcel() with weekPrefs`() {
        val expected = TimePreferences(
            startHour = 1.5,
            endHour = 22.5,
            weekPrefs = arrayOf(
                TimeSpan(0.0, 6.0),
                null,
                TimeSpan(8.25, 17.75),
                null,
                null,
                null,
                TimeSpan(20.0, 23.5)
            )
        )
        val parcel = Parcel.obtain()
        try {
            expected.writeToParcel(parcel, expected.describeContents())
            parcel.setDataPosition(0)
            val actual = TimePreferences.CREATOR.createFromParcel(parcel)
            Assert.assertEquals(expected, actual)
        } finally {
            parcel.recycle()
        }
    }
}
