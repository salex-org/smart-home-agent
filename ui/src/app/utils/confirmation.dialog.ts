import {Component, inject} from "@angular/core";
import {
    MAT_DIALOG_DATA,
    MatDialogActions, MatDialogClose,
    MatDialogContent,
    MatDialogTitle
} from "@angular/material/dialog";
import {MatButton} from "@angular/material/button";

@Component({
    selector: 'confirmation-dialog',
    templateUrl: 'confirmation.dialog.html',
    imports: [MatDialogTitle, MatDialogContent, MatDialogActions, MatButton, MatDialogClose],
    standalone: true
})
export class ConfirmationDialog {
    data = inject(MAT_DIALOG_DATA);
}