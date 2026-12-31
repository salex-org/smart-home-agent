import {Component, inject, Injectable} from "@angular/core";
import {
    MAT_DIALOG_DATA, MatDialog,
    MatDialogContent, MatDialogRef
} from "@angular/material/dialog";
import {MatProgressSpinner} from "@angular/material/progress-spinner";
import {DialogRef} from "@angular/cdk/dialog";

@Component({
    selector: 'processing-dialog',
    templateUrl: 'processing.dialog.html',
    imports: [MatDialogContent, MatProgressSpinner],
    standalone: true
})
export class ProcessingDialog {
    data = inject(MAT_DIALOG_DATA);
}

@Injectable({
    providedIn: 'root'
})
export class ProcessingDialogService {
    private dialogRef ?: MatDialogRef<ProcessingDialog>;

    private dialog = inject(MatDialog);

    public open(message: string): void {
        this.dialogRef = this.dialog.open(ProcessingDialog, {
            data: {
                title: message
            },
            disableClose: true,
            maxWidth: "150px",
            minWidth: "150px"
        });
    }

    public close() : void {
        this.dialogRef?.close()
    }
}