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
class ProjectParcelableTest {
    @Test
    fun `Test Creator createFromParcel()`() {
        val expected = Project()
        val parcel = Parcel.obtain()
        expected.writeToParcel(parcel, expected.describeContents())

        // Reset parcel for reading.
        parcel.setDataPosition(0)
        val actual = Project.CREATOR.createFromParcel(parcel)
        Assert.assertEquals(expected, actual)
    }

    @Test
    fun `Test Creator createFromParcel with gui URLs`() {
        val expected = Project(guiURLs = mutableListOf(
                GuiUrl("Website", "Project website", "https://example.com"),
                GuiUrl("Forums", "Project forums", "https://example.com/forums")))
        val parcel = Parcel.obtain()
        expected.writeToParcel(parcel, expected.describeContents())

        parcel.setDataPosition(0)
        val actual = Project.CREATOR.createFromParcel(parcel)
        Assert.assertEquals(expected, actual)
    }

    @Test
    fun `Test Creator newArray()`() {
        val array = Project.CREATOR.newArray(2)
        Assert.assertNotNull(array)
        Assert.assertEquals(2, array.size)
    }
}
